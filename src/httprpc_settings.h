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

} // namespace settings

#endif // BITCOIN_HTTPRPC_SETTINGS_H
