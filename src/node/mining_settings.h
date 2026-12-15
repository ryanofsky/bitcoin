// Copyright (c) The Bitcoin Core developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or https://opensource.org/license/mit.

#ifndef BITCOIN_NODE_MINING_SETTINGS_H
#define BITCOIN_NODE_MINING_SETTINGS_H

#include <common/setting.h>
#include <node/settings.h>
#include <policy/feerate.h>

#include <string>
#include <vector>

namespace settings {

using PrintPriority = common::Setting<
    "-printpriority", std::optional<bool>, common::SettingOptions{.legacy = true, .debug_only = true},
    "Log transaction fee rate in %s/kvB when mining blocks (default: %u)">
    ::HelpFn<[](const auto& help) { return help.Format(CURRENCY_UNIT, node::DEFAULT_PRINT_MODIFIED_FEE); }>
    ::Category<OptionsCategory::DEBUG_TEST>;

} // namespace settings

#endif // BITCOIN_NODE_MINING_SETTINGS_H
