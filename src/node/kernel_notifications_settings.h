// Copyright (c) The Bitcoin Core developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or https://opensource.org/license/mit.

#ifndef BITCOIN_NODE_KERNEL_NOTIFICATIONS_SETTINGS_H
#define BITCOIN_NODE_KERNEL_NOTIFICATIONS_SETTINGS_H

#include <common/setting.h>

#include <string>
#include <vector>

namespace settings {

using AlertNotify = common::Setting<
    "-alertnotify=<cmd>", std::string, common::SettingOptions{.legacy = true},
    "Execute command when an alert is raised (%s in cmd is replaced by message)">;

} // namespace settings

#endif // BITCOIN_NODE_KERNEL_NOTIFICATIONS_SETTINGS_H
