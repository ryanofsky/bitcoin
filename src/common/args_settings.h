// Copyright (c) The Bitcoin Core developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or https://opensource.org/license/mit.

#ifndef BITCOIN_COMMON_ARGS_SETTINGS_H
#define BITCOIN_COMMON_ARGS_SETTINGS_H

#include <common/setting.h>

#include <string>
#include <vector>

namespace settings {

using Help = common::Setting<
    "-help", bool, common::SettingOptions{.legacy = true},
    "Print this help message and exit (also -h or -?)">;

} // namespace settings

#endif // BITCOIN_COMMON_ARGS_SETTINGS_H
