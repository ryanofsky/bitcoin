// Copyright (c) The Bitcoin Core developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or https://opensource.org/license/mit.

#ifndef BITCOIN_NODE_MEMPOOL_SETTINGS_H
#define BITCOIN_NODE_MEMPOOL_SETTINGS_H

#include <common/setting.h>
#include <kernel/mempool_options.h>

#include <string>
#include <vector>

namespace settings {

using MaxMemPool = common::Setting<
    "-maxmempool=<n>", std::optional<int64_t>, common::SettingOptions{.legacy = true},
    "Keep the transaction memory pool below <n> megabytes (default: %u)">
    ::HelpArgs<DEFAULT_MAX_MEMPOOL_SIZE_MB>;

using MempoolExpiry = common::Setting<
    "-mempoolexpiry=<n>", std::optional<int64_t>, common::SettingOptions{.legacy = true},
    "Do not keep transactions in the mempool longer than <n> hours (default: %u)">
    ::HelpArgs<DEFAULT_MEMPOOL_EXPIRY_HOURS>;

} // namespace settings

#endif // BITCOIN_NODE_MEMPOOL_SETTINGS_H
