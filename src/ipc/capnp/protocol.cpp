// Copyright (c) 2021-present The Bitcoin Core developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or http://www.opensource.org/licenses/mit-license.php.

#include <interfaces/init.h>
#include <ipc/capnp/context.h>
#include <ipc/capnp/init.capnp.h>
#include <ipc/capnp/init.capnp.proxy.h>
#include <ipc/capnp/protocol.h>
#include <ipc/exception.h>
#include <ipc/protocol.h>
#include <kj/async.h>
#include <mp/proxy-io.h>
#include <mp/proxy-types.h>
#include <mp/util.h>
#include <sync.h>
#include <util/log.h>
#include <util/threadnames.h>

#include <cassert>
#include <cerrno>
#include <future>
#include <list>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <sys/socket.h>
#include <system_error>
#include <thread>

namespace ipc {
namespace capnp {
namespace {

mp::Log GetRequestedIPCLogLevel()
{
    if (util::log::ShouldTraceLog(BCLog::IPC)) return mp::Log::Trace;
    if (util::log::ShouldDebugLog(BCLog::IPC)) return mp::Log::Debug;

    // Info, Warning, and Error are logged unconditionally
    return mp::Log::Info;
}

void IpcLogFn(mp::LogMessage message)
{
    switch (message.level) {
    case mp::Log::Trace:
        LogTrace(BCLog::IPC, "%s", message.message);
        return;
    case mp::Log::Debug:
        LogDebug(BCLog::IPC, "%s", message.message);
        return;
    case mp::Log::Info:
        LogInfo("ipc: %s", message.message);
        return;
    case mp::Log::Warning:
        LogWarning("ipc: %s", message.message);
        return;
    case mp::Log::Error:
        LogError("ipc: %s", message.message);
        return;
    case mp::Log::Raise:
        LogError("ipc: %s", message.message);
        throw Exception(message.message);
    } // no default case, so the compiler can warn about missing cases

    // Be conservative and assume that if MP ever adds a new log level, it
    // should only be shown at our most verbose level.
    LogTrace(BCLog::IPC, "%s", message.message);
}

class CapnpProtocol : public Protocol
{
public:
    CapnpProtocol(const char* exe_name) : m_exe_name{exe_name} {}
    ~CapnpProtocol() noexcept(true)
    {
        WITH_LOCK(m_loop_mutex, m_start_loop_ref.reset());
        if (m_loop_thread.joinable()) m_loop_thread.join();
        assert(WITH_LOCK(m_loop_mutex, return !m_loop));
    };
    std::unique_ptr<interfaces::Init> connect(mp::Stream stream) override EXCLUSIVE_LOCKS_REQUIRED(!m_loop_mutex)
    {
        startLoop();
        mp::EventLoopRef ref{requireLoopRef()};
        return mp::ConnectStream<messages::Init>(*ref, std::move(stream));
    }
    void listen(mp::SocketId listen_fd, interfaces::Init& init, std::optional<size_t> max_connections) override EXCLUSIVE_LOCKS_REQUIRED(!m_loop_mutex)
    {
        startLoop();
        mp::EventLoopRef ref{requireLoopRef()};
        if (::listen(listen_fd, /*backlog=*/5) != 0) {
            throw std::system_error(errno, std::system_category());
        }
        mp::ListenConnections<messages::Init>(*ref, listen_fd, init, max_connections);
    }
    void serve(interfaces::Init& init, const std::function<mp::Stream()>& make_stream) override EXCLUSIVE_LOCKS_REQUIRED(!m_loop_mutex)
    {
        mp::CurrentThread().thread_name = mp::ThreadName(m_exe_name);
        mp::LogOptions opts = {
            .log_fn = IpcLogFn,
            .log_level = GetRequestedIPCLogLevel()
        };
        mp::EventLoop* loop;
        std::optional<mp::EventLoopRef> setup_ref;
        {
            LOCK(m_loop_mutex);
            assert(!m_loop);
            loop = &m_loop.emplace(m_exe_name, std::move(opts), &m_context);
            setup_ref.emplace(*loop);
        }
        // Unlike startLoop(), serve() does not keep a long-lived reference to
        // the loop. The parent connection and any other connections hold
        // their own references, and the loop exits after the last one is
        // gone. setup_ref is only held until the parent connection exists, so
        // the make_stream() callback can call makeStream() and so the
        // reference count does not drop to 0 before loop() starts.
        auto [server, it] = mp::ServeStream<messages::Init>(*loop, make_stream(), init);
        m_parent_connection = &*it;
        setup_ref.reset();
        loop->loop();
        LOCK(m_loop_mutex);
        m_loop.reset();
    }
    void disconnectIncoming() override EXCLUSIVE_LOCKS_REQUIRED(!m_loop_mutex)
    {
        // Return early instead of throwing if the event loop is not running.
        // Shutdown() calls this in every process with IPC support, including
        // processes that never started listening and processes whose parent
        // process has disconnected and whose loop has already exited.
        auto ref{loopRef()};
        if (!ref) return;
        // Delete incoming connections, except the connection to a parent
        // process (if there is one), since a parent process should be able to
        // monitor and control this process, even during shutdown.
        (*ref)->sync([&] {
            std::erase_if((*ref)->m_incoming_connections, [this](mp::Connection& c) { return &c != m_parent_connection; });
        });
    }
    mp::Stream makeStream(mp::SocketId socket) override EXCLUSIVE_LOCKS_REQUIRED(!m_loop_mutex)
    {
        startLoop();
        mp::EventLoopRef ref{requireLoopRef()};
        return mp::MakeStream(*ref, socket);
    }
    void addCleanup(std::type_index type, void* iface, std::function<void()> cleanup) override
    {
        mp::ProxyTypeRegister::types().at(type)(iface).cleanup_fns.emplace_back(std::move(cleanup));
    }
    Context& context() override { return m_context; }
    //! Start an event loop on a background thread if no loop is running. If a
    //! loop is already running, because serve() or an earlier startLoop() call
    //! started it, do nothing and let the caller use that loop.
    //!
    //! A loop started here keeps running until this CapnpProtocol object is
    //! destroyed and all connections are closed, not just until all
    //! connections are closed, because m_start_loop_ref holds a reference to
    //! it until the destructor releases it. This lets connect() and listen()
    //! be called at any time without the loop exiting in between.
    void startLoop() EXCLUSIVE_LOCKS_REQUIRED(!m_loop_mutex)
    {
        if (WITH_LOCK(m_loop_mutex, return m_loop.has_value())) return;
        std::promise<void> promise;
        m_loop_thread = std::thread([&] {
            util::ThreadRename("capnp-loop");
            mp::LogOptions opts = {
                .log_fn = IpcLogFn,
                .log_level = GetRequestedIPCLogLevel()
            };
            mp::EventLoop* loop;
            {
                LOCK(m_loop_mutex);
                loop = &m_loop.emplace(m_exe_name, std::move(opts), &m_context);
                m_start_loop_ref.emplace(*loop);
            }
            promise.set_value();
            loop->loop();
            LOCK(m_loop_mutex);
            m_loop.reset();
        });
        promise.get_future().wait();
    }
    //! Return a reference that keeps the event loop running, or nullopt if the
    //! loop is not running or is about to exit. Code that uses the loop
    //! outside of an IPC request should hold a reference while it does, since
    //! in serve() mode nothing else may be keeping the loop running.
    [[nodiscard]] std::optional<mp::EventLoopRef> loopRef() EXCLUSIVE_LOCKS_REQUIRED(!m_loop_mutex)
    {
        // Holding m_loop_mutex prevents serve() and startLoop() from destroying
        // the EventLoop object while it is accessed below.
        LOCK(m_loop_mutex);
        if (!m_loop) return std::nullopt;
        // Only add a reference if another reference already exists. loop()
        // returns after the reference count drops to 0, and nothing can
        // increment the count from 0 after that, so a nonzero count means
        // loop() has not returned and won't return while the new reference is
        // held. Check m_num_refs instead of calling EventLoop::done(), because
        // done() also reads m_async_fns, which is only set while loop() is
        // running, so calling it before loop() starts or after it returns is
        // undefined behavior.
        mp::Lock lock(m_loop->m_mutex);
        if (m_loop->m_num_refs == 0) return std::nullopt;
        std::optional<mp::EventLoopRef> ref;
        ref.emplace(*m_loop, &lock);
        ref->m_lock = nullptr; // Lock m_mutex again when the reference is released.
        return ref;
    }
    [[nodiscard]] mp::EventLoopRef requireLoopRef() EXCLUSIVE_LOCKS_REQUIRED(!m_loop_mutex)
    {
        auto ref{loopRef()};
        if (!ref) throw Exception("IPC event loop is not running");
        return std::move(*ref);
    }
    const char* m_exe_name;
    Context m_context;
    //! Guards m_loop and m_start_loop_ref.
    Mutex m_loop_mutex;
    //! EventLoop object which manages I/O events for all connections.
    std::optional<mp::EventLoop> m_loop GUARDED_BY(m_loop_mutex);
    //! Reference to the event loop started by startLoop(), released by the
    //! destructor. Not set when serve() started the loop, including when
    //! connect() or listen() are called afterward and reuse that loop, so
    //! serve()'s loop exits after its last connection is closed.
    std::optional<mp::EventLoopRef> m_start_loop_ref GUARDED_BY(m_loop_mutex);
    //! Connection to parent, if this is a child process spawned by a parent process.
    mp::Connection* m_parent_connection{nullptr};
    std::thread m_loop_thread;
};
} // namespace

std::unique_ptr<Protocol> MakeCapnpProtocol(const char* exe_name) { return std::make_unique<CapnpProtocol>(exe_name); }
} // namespace capnp
} // namespace ipc
