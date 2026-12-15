// Copyright (c) The Bitcoin Core developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or https://opensource.org/license/mit.

#ifndef BITCOIN_HTTPRPC_SETTINGS_H
#define BITCOIN_HTTPRPC_SETTINGS_H

#include <common/setting.h>

#include <string>
#include <vector>

namespace settings {

using RpcUser = common::Setting<
    "-rpcuser=<user>", std::string, common::SettingOptions{.legacy = true, .sensitive = true},
    "Username for JSON-RPC connections">
    ::Category<OptionsCategory::RPC>;

using RpcAuth = common::Setting<
    "-rpcauth=<userpw>", std::vector<std::string>, common::SettingOptions{.legacy = true, .sensitive = true},
    "Username and HMAC-SHA-256 hashed password for JSON-RPC connections. The field <userpw> comes in the format: <USERNAME>:<SALT>$<HASH>. A canonical python script is included in share/rpcauth. The client then connects normally using the rpcuser=<USERNAME>/rpcpassword=<PASSWORD> pair of arguments. This option can be specified multiple times">
    ::Category<OptionsCategory::RPC>;

} // namespace settings

#endif // BITCOIN_HTTPRPC_SETTINGS_H
