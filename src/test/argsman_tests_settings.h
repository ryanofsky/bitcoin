// Copyright (c) The Bitcoin Core developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or https://opensource.org/license/mit.

#ifndef BITCOIN_TEST_ARGSMAN_TESTS_SETTINGS_H
#define BITCOIN_TEST_ARGSMAN_TESTS_SETTINGS_H

#include <common/setting.h>

#include <string>
#include <vector>

namespace settings {

using RegTest = common::Setting<
    "-regtest", common::Unused, common::SettingOptions{.legacy = true},
    "regtest">;

using TestNet4 = common::Setting<
    "-testnet4", common::Unused, common::SettingOptions{.legacy = true},
    "testnet4">;

using H = common::Setting<
    "-h", std::vector<std::string>, common::SettingOptions{.legacy = true}>;

} // namespace settings

#endif // BITCOIN_TEST_ARGSMAN_TESTS_SETTINGS_H
