// Copyright (c) 2025 The Bitcoin Core developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or http://www.opensource.org/licenses/mit-license.php.

#include <common/args.h>
#include <common/setting.h>
#include <test/util/common.h>
#include <test/util/setting_types.h>
#include <test/util/setup_common.h>
#include <tinyformat.h>
#include <uint256.h>
#include <util/fs.h>
#include <util/strencodings.h>

#include <boost/test/unit_test.hpp>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <optional>
#include <stdexcept>
#include <string>
#include <variant>
#include <vector>

using common::Disabled;
using common::Enabled;
using common::Field;
using common::Setting;
using common::SettingGroup;
using common::SettingOptions;

namespace example_types {
struct Address {
    std::string host;
    uint16_t port;
};
} // namespace example_types

template <>
struct common::SettingType<example_types::Address> {
    using underlying = std::string;
    static constexpr const char* expected{"set to a host[:port] address"};
    static std::optional<example_types::Address> FromUnderlying(const std::string& value)
    {
        example_types::Address addr{"", 8333};
        if (!SplitHostPort(value, addr.port, addr.host) || addr.host.empty()) return std::nullopt;
        return addr;
    }
};

BOOST_FIXTURE_TEST_SUITE(setting_options_tests, BasicTestingSetup)

//! Example showing how to declare settings for a struct holding the options of
//! some part of the application, and test of the syntax and values the settings
//! accept. Each setting is bound to a struct member with common::Field, and
//! the settings are listed in a SettingGroup, whose Update() function assigns
//! the members whose settings were specified, so default values are only
//! written once, as member initializers.
namespace example_options {
using example_types::Address;
using example_types::BlockHash;
using example_types::Network;

struct RescanOptions {
    std::optional<int> start_height;
};

struct Options {
    //! Whether to use UPnP to map the listening port.
    //! Example of a boolean option defaulting to false.
    bool enable_upnp{false};

    //! Whether to listen for RPC commands.
    //! Example of a boolean option defaulting to true.
    bool enable_rpc_server{true};

    //! Whether to look for peers with DNS lookup.
    //! Example of a boolean option without a default value. (If unspecified,
    //! default behavior depends on other options.)
    std::optional<bool> enable_dns_seed;

    //! Amount of time to ban peers.
    //! Example of a custom setting type specified as an integer.
    std::chrono::seconds bantime{86400};

    //! Equivalent bytes per sigop.
    //! Example of an integer setting with a range check, where negation is
    //! disallowed.
    int bytes_per_sigop{20};

    //! Hash of block to assume valid and skip script verification.
    //! Example of a custom setting type specified as a string, which can
    //! also be negated.
    std::optional<BlockHash> assumevalid;

    //! Path to log file.
    //! Example of a path option with a default value.
    fs::path log_file{"debug.log"};

    //! Chain name.
    //! Example of an enum used as a custom setting type.
    Network chain{Network::MAIN};

    //! Whether to rescan wallets, starting from an optional height.
    //! Example of an integer setting that can also be specified without a
    //! value.
    std::optional<RescanOptions> wallet_rescan;

    //! Whether to bind to an IPC socket. Disabled to not bind, Enabled to
    //! bind to the default path, and string to bind to the specified path.
    //! Example of a string setting that can also be specified without a
    //! value.
    std::variant<Disabled, Enabled, std::string> ipc_bind;

    //! Paths of block files to load before starting.
    //! Example of a list setting with a check of each value.
    std::vector<fs::path> load_block;

    //! Addresses to listen on.
    //! Example of a list of a custom type, where negating the setting is
    //! different than not specifying it.
    std::optional<std::vector<Address>> listen_addresses;
};

// Functions assigning struct members in ways that are specific to the struct.
// The type of the second parameter is the type of the setting, which
// determines what syntax the setting accepts.

void SetAssumeValid(std::optional<BlockHash>& out, const std::variant<Disabled, BlockHash>& value)
{
    const auto* hash{std::get_if<BlockHash>(&value)};
    out = hash ? std::optional{*hash} : std::nullopt;
}

void SetRescan(std::optional<RescanOptions>& out, const std::variant<Enabled, Disabled, int>& value)
{
    if (std::holds_alternative<Enabled>(value)) {
        // If -rescan was passed with no height, enable wallet rescan with
        // default options.
        out.emplace();
    } else if (const auto* height{std::get_if<int>(&value)}) {
        // If -rescan=<height> was passed, enable wallet rescan from the
        // specified height.
        out = RescanOptions{.start_height = *height};
    } else {
        out.reset();
    }
}

using Upnp = Setting<"-upnp", Field<&Options::enable_upnp>, SettingOptions{},
    "Use UPnP to map the listening port (default: %u)">
    ::Category<OptionsCategory::CONNECTION>;

using RpcServer = Setting<"-rpcserver", Field<&Options::enable_rpc_server>, SettingOptions{},
    "Whether to enable RPC server (default: %u)">
    ::Category<OptionsCategory::CONNECTION>;

using DnsSeed = Setting<"-dnsseed", Field<&Options::enable_dns_seed>, SettingOptions{},
    "Query for peer addresses via DNS lookup">
    ::Category<OptionsCategory::CONNECTION>;

using BanTime = Setting<"-bantime=<n>", Field<&Options::bantime>, SettingOptions{},
    "Ban time in seconds (default: %u)">
    ::Check<[](std::chrono::seconds value) { return value.count() < 0 ? "It must not be negative." : ""; }>
    ::Category<OptionsCategory::CONNECTION>;

using BytesPerSigop = Setting<"-bytespersigop=<n>", Field<&Options::bytes_per_sigop>, SettingOptions{.allow_disabled = false},
    "Bytes per sigop (default: %u)">
    ::Check<[](int value) { return value < 1 ? "It must be at least 1." : ""; }>
    ::Category<OptionsCategory::CONNECTION>;

using AssumeValid = Setting<"-assumevalid=<hex>", Field<&Options::assumevalid, SetAssumeValid>, SettingOptions{},
    "Assume this block and its ancestors are valid">
    ::Category<OptionsCategory::CONNECTION>;

using LogFile = Setting<"-logfile=<file>", Field<&Options::log_file>, SettingOptions{},
    "Log file (default: %s)">
    ::HelpFn<[](const auto& help) { return help.Format(fs::PathToString(help.DefaultValue())); }>
    ::Category<OptionsCategory::CONNECTION>;

using Chain = Setting<"-chain=<chain>", Field<&Options::chain>, SettingOptions{},
    "Network chain (default: %s)">
    ::Category<OptionsCategory::CONNECTION>;

using Rescan = Setting<"-rescan=<height>", Field<&Options::wallet_rescan, SetRescan>, SettingOptions{},
    "Rescan wallets, optionally from the specified height">
    ::Category<OptionsCategory::CONNECTION>;

using IpcBind = Setting<"-ipcbind=<address>", Field<&Options::ipc_bind>, SettingOptions{},
    "Bind to an IPC socket">
    ::Category<OptionsCategory::CONNECTION>;

using LoadBlock = Setting<"-loadblock=<file>", Field<&Options::load_block>, SettingOptions{},
    "Load blocks from a file on startup">
    ::Check<[](const fs::path& path) { return path.extension() == ".dat" ? "" : "It must be a .dat file."; }>
    ::Category<OptionsCategory::CONNECTION>;

using Listen = Setting<"-listen=<address>", Field<&Options::listen_addresses>, SettingOptions{},
    "Listen on an address">
    ::Category<OptionsCategory::CONNECTION>;

//! Return Options::ipc_bind as a human readable string for easier testing.
std::string IpcBindStr(const Options& options)
{
    if (const auto* address{std::get_if<std::string>(&options.ipc_bind)}) {
        return *address;
    } else if (std::holds_alternative<Enabled>(options.ipc_bind)) {
        // Default address in this example when -ipcbind is specified without an
        // address is "node.sock".
        return "node.sock";
    }
    return "";
}

//! Return Options::load_block as a human readable string for easier testing.
std::string LoadBlockStr(const Options& options)
{
    std::string ret;
    for (const auto& block : options.load_block) {
        if (!ret.empty()) ret += ' ';
        ret += fs::PathToString(block);
    }
    return ret;
}

//! Return Options::listen_addresses as a human readable string for easier
//! testing.
std::string ListenStr(const Options& options)
{
    if (!options.listen_addresses) {
        // Default listening behavior in this example is just to listen on port
        // 8333. In reality, it could be arbitrarily complicated and depend on
        // other settings.
        return "0.0.0.0:8333";
    } else {
        std::string ret;
        for (const auto& addr : *options.listen_addresses) {
            if (!ret.empty()) ret += ' ';
            ret += strprintf("%s:%d", addr.host, addr.port);
        }
        return ret;
    }
}

using OptionsSettings = SettingGroup<Upnp, RpcServer, DnsSeed, BanTime, BytesPerSigop, AssumeValid,
                                     LogFile, Chain, Rescan, IpcBind, LoadBlock, Listen>;

Options ParseOptions(const std::vector<std::string>& opts)
{
    ArgsManager args;
    OptionsSettings::Register(args);
    std::vector<const char*> argv{"ignored"};
    for (const auto& opt : opts) {
        argv.push_back(opt.c_str());
    }
    std::string error;
    if (!args.ParseParameters(argv.size(), argv.data(), error)) {
        throw std::runtime_error(error);
    }
    Options options;
    OptionsSettings::Update(args, options);
    return options;
}
} // namespace example_options

BOOST_AUTO_TEST_CASE(ExampleOptions)
{
    using namespace example_options;

    // Check default upnp value is false
    BOOST_CHECK_EQUAL(ParseOptions({}).enable_upnp, false);
    // Check passing -upnp makes it true.
    BOOST_CHECK_EQUAL(ParseOptions({"-upnp"}).enable_upnp, true);
    // Check passing -upnp=1 makes it true.
    BOOST_CHECK_EQUAL(ParseOptions({"-upnp=1"}).enable_upnp, true);
    // Check adding -upnp= sets it back to default.
    BOOST_CHECK_EQUAL(ParseOptions({"-upnp=1", "-upnp="}).enable_upnp, false);
    // Check passing invalid value.
    BOOST_CHECK_EXCEPTION(ParseOptions({"-upnp=yes"}), std::exception, HasReason{"Cannot set -upnp value to 'yes'. It must be set to 0 or 1."});

    // Check default rpcserver value is true.
    BOOST_CHECK_EQUAL(ParseOptions({}).enable_rpc_server, true);
    // Check passing -norpcserver makes it false.
    BOOST_CHECK_EQUAL(ParseOptions({"-norpcserver"}).enable_rpc_server, false);
    // Check passing -rpcserver=0 makes it false.
    BOOST_CHECK_EQUAL(ParseOptions({"-rpcserver=0"}).enable_rpc_server, false);
    // Check adding -rpcserver= sets it back to default.
    BOOST_CHECK_EQUAL(ParseOptions({"-rpcserver=0", "-rpcserver="}).enable_rpc_server, true);
    // Check passing invalid value.
    BOOST_CHECK_EXCEPTION(ParseOptions({"-rpcserver=yes"}), std::exception, HasReason{"Cannot set -rpcserver value to 'yes'. It must be set to 0 or 1."});

    // Check default dnsseed value is unset.
    BOOST_CHECK(!ParseOptions({}).enable_dns_seed.has_value());
    // Check passing -dnsseed makes it true.
    BOOST_CHECK(ParseOptions({"-dnsseed"}).enable_dns_seed == true);
    // Check passing -dnsseed=1 makes it true.
    BOOST_CHECK(ParseOptions({"-dnsseed=1"}).enable_dns_seed == true);
    // Check passing -nodnsseed makes it false.
    BOOST_CHECK(ParseOptions({"-nodnsseed"}).enable_dns_seed == false);
    // Check passing -dnsseed=0 makes it false.
    BOOST_CHECK(ParseOptions({"-dnsseed=0"}).enable_dns_seed == false);
    // Check adding -dnsseed= sets it back to default.
    BOOST_CHECK(!ParseOptions({"-dnsseed=1", "-dnsseed="}).enable_dns_seed.has_value());
    // Check passing invalid value.
    BOOST_CHECK_EXCEPTION(ParseOptions({"-dnsseed=yes"}), std::exception, HasReason{"Cannot set -dnsseed value to 'yes'. It must be set to 0 or 1."});

    // Check default bantime value.
    BOOST_CHECK_EQUAL(ParseOptions({}).bantime.count(), 86400);
    // Check passing -bantime=3600 overrides it.
    BOOST_CHECK_EQUAL(ParseOptions({"-bantime=3600"}).bantime.count(), 3600);
    // Check passing -nobantime makes it 0.
    BOOST_CHECK_EQUAL(ParseOptions({"-nobantime"}).bantime.count(), 0);
    // Check passing -bantime=0 makes it 0.
    BOOST_CHECK_EQUAL(ParseOptions({"-bantime=0"}).bantime.count(), 0);
    // Check adding -bantime= sets it back to default.
    BOOST_CHECK_EQUAL(ParseOptions({"-bantime=3600", "-bantime="}).bantime.count(), 86400);
    // Check passing invalid values.
    BOOST_CHECK_EXCEPTION(ParseOptions({"-bantime"}), std::exception, HasReason{"Cannot set -bantime with no value. Please specify value with -bantime=value. It must be set to an integer."});
    BOOST_CHECK_EXCEPTION(ParseOptions({"-bantime=abc"}), std::exception, HasReason{"Cannot set -bantime value to 'abc'. It must be set to an integer."});
    BOOST_CHECK_EXCEPTION(ParseOptions({"-bantime=-1000"}), std::exception, HasReason{"Cannot set -bantime value to '-1000'. It must not be negative."});

    // Check default bytespersigop value.
    BOOST_CHECK_EQUAL(ParseOptions({}).bytes_per_sigop, 20);
    // Check passing -bytespersigop=30 overrides it.
    BOOST_CHECK_EQUAL(ParseOptions({"-bytespersigop=30"}).bytes_per_sigop, 30);
    // Check adding -bytespersigop= sets it back to default.
    BOOST_CHECK_EQUAL(ParseOptions({"-bytespersigop=30", "-bytespersigop="}).bytes_per_sigop, 20);
    // Check passing invalid values.
    BOOST_CHECK_EXCEPTION(ParseOptions({"-bytespersigop"}), std::exception, HasReason{"Cannot set -bytespersigop with no value. Please specify value with -bytespersigop=value. It must be set to an integer."});
    BOOST_CHECK_EXCEPTION(ParseOptions({"-nobytespersigop"}), std::exception, HasReason{"Negating of -bytespersigop is meaningless and therefore forbidden"});
    BOOST_CHECK_EXCEPTION(ParseOptions({"-bytespersigop=0"}), std::exception, HasReason{"Cannot set -bytespersigop value to '0'. It must be at least 1."});
    BOOST_CHECK_EXCEPTION(ParseOptions({"-bytespersigop=abc"}), std::exception, HasReason{"Cannot set -bytespersigop value to 'abc'. It must be set to an integer."});

    // Check default assumevalid value is unset.
    BOOST_CHECK(!ParseOptions({}).assumevalid.has_value());
    // Check passing -assumevalid=<hash> makes it set that hash.
    BOOST_CHECK(ParseOptions({"-assumevalid=0000111122223333444455556666777788889999aaaabbbbccccddddeeeeffff"}).assumevalid.value().hash == uint256{"0000111122223333444455556666777788889999aaaabbbbccccddddeeeeffff"});
    // Check passing -noassumevalid makes it not assumevalid.
    BOOST_CHECK(!ParseOptions({"-noassumevalid"}).assumevalid.has_value());
    // Check adding -assumevalid= sets it back to default.
    BOOST_CHECK(!ParseOptions({"-assumevalid=0000111122223333444455556666777788889999aaaabbbbccccddddeeeeffff", "-assumevalid="}).assumevalid.has_value());
    // Check passing invalid values.
    BOOST_CHECK_EXCEPTION(ParseOptions({"-assumevalid"}), std::exception, HasReason{"Cannot set -assumevalid with no value. Please specify value with -assumevalid=value. It must be negated or set to a block hash."});
    BOOST_CHECK_EXCEPTION(ParseOptions({"-assumevalid=1"}), std::exception, HasReason{"Cannot set -assumevalid value to '1'. It must be negated or set to a block hash."});

    // Check default logfile value.
    BOOST_CHECK_EQUAL(ParseOptions({}).log_file, fs::path{"debug.log"});
    // Check passing -logfile=custom.log overrides it.
    BOOST_CHECK_EQUAL(ParseOptions({"-logfile=custom.log"}).log_file, fs::path{"custom.log"});
    // Check passing -nologfile disables logging.
    BOOST_CHECK_EQUAL(ParseOptions({"-nologfile"}).log_file, fs::path{});
    // Check adding -logfile= sets it back to default.
    BOOST_CHECK_EQUAL(ParseOptions({"-logfile=custom.log", "-logfile="}).log_file, fs::path{"debug.log"});
    BOOST_CHECK_EQUAL(ParseOptions({"-nologfile", "-logfile="}).log_file, fs::path{"debug.log"});
    // Check passing invalid values.
    BOOST_CHECK_EXCEPTION(ParseOptions({"-logfile"}), std::exception, HasReason{"Cannot set -logfile with no value. Please specify value with -logfile=value. It must be set to a path."});

    // Check default chain value.
    BOOST_CHECK(ParseOptions({}).chain == example_options::Network::MAIN);
    // Check passing -chain=regtest overrides it.
    BOOST_CHECK(ParseOptions({"-chain=regtest"}).chain == example_options::Network::REGTEST);
    // Check adding -chain= sets it back to default.
    BOOST_CHECK(ParseOptions({"-chain=regtest", "-chain="}).chain == example_options::Network::MAIN);
    // Check passing invalid values.
    BOOST_CHECK_EXCEPTION(ParseOptions({"-chain"}), std::exception, HasReason{"Cannot set -chain with no value. Please specify value with -chain=value. It must be main, test or regtest."});
    BOOST_CHECK_EXCEPTION(ParseOptions({"-chain=abc"}), std::exception, HasReason{"Cannot set -chain value to 'abc'. It must be main, test or regtest."});
    BOOST_CHECK_EXCEPTION(ParseOptions({"-nochain"}), std::exception, HasReason{"Negating of -chain is meaningless and therefore forbidden"});

    // Check default rescan value is unset.
    BOOST_CHECK(!ParseOptions({}).wallet_rescan);
    // Check passing -rescan makes it rescan from default height
    BOOST_CHECK(!ParseOptions({"-rescan"}).wallet_rescan.value().start_height.has_value());
    // Check passing -rescan=500000 makes it scan from specified height.
    BOOST_CHECK(ParseOptions({"-rescan=500000"}).wallet_rescan.value().start_height == 500000);
    // Check passing -norescan makes it not rescan.
    BOOST_CHECK(!ParseOptions({"-norescan"}).wallet_rescan);
    // Check passing -rescan=0 and -rescan=1 are treated as heights, not as
    // disabling and enabling the setting.
    BOOST_CHECK(ParseOptions({"-rescan=0"}).wallet_rescan.value().start_height == 0);
    BOOST_CHECK(ParseOptions({"-rescan=1"}).wallet_rescan.value().start_height == 1);
    // Check adding -rescan= sets it back to default.
    BOOST_CHECK(!ParseOptions({"-rescan=500000", "-rescan="}).wallet_rescan);
    // Check passing invalid value.
    BOOST_CHECK_EXCEPTION(ParseOptions({"-rescan=yes"}), std::exception, HasReason{"Cannot set -rescan value to 'yes'. It must be specified without a value or negated or set to an integer."});

    // Check default ipcbind value is disabled.
    BOOST_CHECK_EQUAL(IpcBindStr(ParseOptions({})), "");
    // Check passing -ipcbind enables it at default address.
    BOOST_CHECK_EQUAL(IpcBindStr(ParseOptions({"-ipcbind"})), "node.sock");
    // Check passing -noipcbind makes it disabled.
    BOOST_CHECK_EQUAL(IpcBindStr(ParseOptions({"-noipcbind"})), "");
    // Check passing -ipcbind=address sets an address.
    BOOST_CHECK_EQUAL(IpcBindStr(ParseOptions({"-ipcbind=address"})), "address");
    // Check adding -ipcbind= sets it back to default.
    BOOST_CHECK_EQUAL(IpcBindStr(ParseOptions({"-ipcbind=address", "-ipcbind="})), "");

    // Check default loadblock value is empty.
    BOOST_CHECK_EQUAL(LoadBlockStr(ParseOptions({})), "");
    // Check passing -loadblock can set multiple values.
    BOOST_CHECK_EQUAL(LoadBlockStr(ParseOptions({"-loadblock=a.dat", "-loadblock=b.dat"})), "a.dat b.dat");
    // Check passing -noloadblock clears previous values.
    BOOST_CHECK_EQUAL(LoadBlockStr(ParseOptions({"-loadblock=a.dat", "-noloadblock", "-loadblock=b.dat", "-loadblock=c.dat"})), "b.dat c.dat");
    // Check passing invalid values.
    BOOST_CHECK_EXCEPTION(ParseOptions({"-loadblock"}), std::exception, HasReason{"Cannot set -loadblock with no value. Please specify value with -loadblock=value. It must be set to a path."});
    BOOST_CHECK_EXCEPTION(ParseOptions({"-loadblock=a"}), std::exception, HasReason{"Cannot set -loadblock value to 'a'. It must be a .dat file."});

    // Check default listen value.
    BOOST_CHECK_EQUAL(ListenStr(ParseOptions({})), "0.0.0.0:8333");
    // Check passing -listen can set multiple values.
    BOOST_CHECK_EQUAL(ListenStr(ParseOptions({"-listen=a", "-listen=b:8444"})), "a:8333 b:8444");
    // Check passing -nolisten clears previous values.
    BOOST_CHECK_EQUAL(ListenStr(ParseOptions({"-listen=a", "-nolisten", "-listen=b", "-listen=c"})), "b:8333 c:8333");
    // Check final -nolisten disables listening.
    BOOST_CHECK_EQUAL(ListenStr(ParseOptions({"-listen=a", "-nolisten"})), "");
    // Check adding -listen= sets it back to default.
    BOOST_CHECK_EQUAL(ListenStr(ParseOptions({"-listen=a", "-listen="})), "0.0.0.0:8333");
    // Check passing invalid values.
    BOOST_CHECK_EXCEPTION(ParseOptions({"-listen"}), std::exception, HasReason{"Cannot set -listen with no value. Please specify value with -listen=value. It must be set to a host[:port] address."});
    BOOST_CHECK_EXCEPTION(ParseOptions({"-listen=:8333"}), std::exception, HasReason{"Cannot set -listen value to ':8333'. It must be set to a host[:port] address."});
}

BOOST_AUTO_TEST_CASE(ExampleOptionsHelp)
{
    ArgsManager args;
    example_options::OptionsSettings::Register(args);
    BOOST_CHECK_EQUAL(args.GetHelpMessage(),
        "Connection options:\n"
        "\n"
        "  -assumevalid=<hex>\n"
        "       Assume this block and its ancestors are valid\n"
        "\n"
        "  -bantime=<n>\n"
        "       Ban time in seconds (default: 86400)\n"
        "\n"
        "  -bytespersigop=<n>\n"
        "       Bytes per sigop (default: 20)\n"
        "\n"
        "  -chain=<chain>\n"
        "       Network chain (default: main)\n"
        "\n"
        "  -dnsseed\n"
        "       Query for peer addresses via DNS lookup\n"
        "\n"
        "  -ipcbind=<address>\n"
        "       Bind to an IPC socket\n"
        "\n"
        "  -listen=<address>\n"
        "       Listen on an address\n"
        "\n"
        "  -loadblock=<file>\n"
        "       Load blocks from a file on startup\n"
        "\n"
        "  -logfile=<file>\n"
        "       Log file (default: debug.log)\n"
        "\n"
        "  -rescan=<height>\n"
        "       Rescan wallets, optionally from the specified height\n"
        "\n"
        "  -rpcserver\n"
        "       Whether to enable RPC server (default: 1)\n"
        "\n"
        "  -upnp\n"
        "       Use UPnP to map the listening port (default: 0)\n"
        "\n");
}

//! Settings that were already declared with a type can be bound to struct
//! members with the Field accessor, including legacy settings, and listed in
//! a SettingGroup.
BOOST_AUTO_TEST_CASE(FieldAccessor)
{
    struct Options {
        int number{5};
        bool flag{true};
        std::optional<std::vector<std::string>> names;
        size_t name_chars{0};
    };
    using Number = Setting<"-number", int, SettingOptions{}, "Number (default: %d)">::Default<7>;
    using Flag = Setting<"-flag", std::optional<bool>, SettingOptions{.legacy = true}>;
    using Names = Setting<"-name", std::vector<std::string>, SettingOptions{.legacy = true}>;
    using NumberField = Number::Field<&Options::number>;
    using FlagField = Flag::Field<&Options::flag>;
    using NamesField = Names::Field<&Options::names>;
    using NameCharsField = Names::Field<&Options::name_chars, [](size_t& out, const std::vector<std::string>& names) {
        for (const auto& name : names) out += name.size();
    }>;

    // Groups can contain other groups for the same struct.
    using Group = SettingGroup<NumberField, FlagField, SettingGroup<NamesField, NameCharsField>>;

    // A setting bound with the accessor keeps its help text and default.
    BOOST_CHECK_EQUAL(NumberField::Help(), "Number (default: 7)");

    auto parse{[](const std::vector<const char*>& opts, Options& options) {
        ArgsManager args;
        SettingGroup<Number, Flag, Names>::Register(args);
        std::vector<const char*> argv{"ignored"};
        argv.insert(argv.end(), opts.begin(), opts.end());
        std::string error;
        BOOST_REQUIRE(args.ParseParameters(argv.size(), argv.data(), error));
        Group::Update(args, options);
    }};

    // Members are left alone if settings are not specified, even if the
    // setting was declared with a different default.
    Options unset;
    parse({}, unset);
    BOOST_CHECK_EQUAL(unset.number, 5);
    BOOST_CHECK_EQUAL(unset.flag, true);
    BOOST_CHECK(!unset.names);
    BOOST_CHECK_EQUAL(unset.name_chars, 0U);

    Options set;
    parse({"-number=3", "-noflag", "-name=ab", "-name=cde"}, set);
    BOOST_CHECK_EQUAL(set.number, 3);
    BOOST_CHECK_EQUAL(set.flag, false);
    BOOST_CHECK(set.names == (std::vector<std::string>{"ab", "cde"}));
    BOOST_CHECK_EQUAL(set.name_chars, 5U);
}

BOOST_AUTO_TEST_SUITE_END()
