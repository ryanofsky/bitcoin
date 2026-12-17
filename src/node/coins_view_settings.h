// Copyright (c) The Bitcoin Core developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or https://opensource.org/license/mit.

#ifndef BITCOIN_NODE_COINS_VIEW_SETTINGS_H
#define BITCOIN_NODE_COINS_VIEW_SETTINGS_H

#include <common/setting.h>
#include <node/caches.h>

#include <string>
#include <vector>

namespace settings {

using DbBatchSize = common::Setting<
    "-dbbatchsize", std::optional<int64_t>, common::SettingOptions{.debug_only = true, .allow_disabled = false},
    "Maximum database write batch size in bytes (default: %u)">
    ::HelpArgs<DEFAULT_DB_CACHE_BATCH>
    // Up to 1 GiB.
    ::Range<0, int64_t{1} << 30>;

using DbCrashRatio = common::Setting<
    "-dbcrashratio", std::optional<int>, common::SettingOptions{}>
    ::Category<OptionsCategory::HIDDEN>
    ::Min<0>;

} // namespace settings

#endif // BITCOIN_NODE_COINS_VIEW_SETTINGS_H
