// Copyright (c) The Bitcoin Core developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or https://opensource.org/license/mit.

#ifndef BITCOIN_BITCOIN_SETTINGS_H
#define BITCOIN_BITCOIN_SETTINGS_H

#include <common/setting.h>

#include <string>
#include <vector>

using IpcconnectSetting = common::Setting<
    "-ipcconnect", common::Unset, common::SettingOptions{.legacy = true}>;

using IpcchildSetting = common::Setting<
    "-ipcchild", common::Unset, common::SettingOptions{.legacy = true}>;

#endif // BITCOIN_BITCOIN_SETTINGS_H
