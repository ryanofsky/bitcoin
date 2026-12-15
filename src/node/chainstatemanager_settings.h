// Copyright (c) The Bitcoin Core developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or https://opensource.org/license/mit.

#ifndef BITCOIN_NODE_CHAINSTATEMANAGER_SETTINGS_H
#define BITCOIN_NODE_CHAINSTATEMANAGER_SETTINGS_H

#include <common/setting.h>

#include <string>
#include <vector>

namespace settings {

using AssumeValid = common::Setting<
    "-assumevalid=<hex>", std::optional<std::string>, common::SettingOptions{.legacy = true},
    "If this block is in the chain assume that it and its ancestors are valid and potentially skip their script verification (0 to verify all, default: %s, testnet3: %s, testnet4: %s, signet: %s)">
    ::HelpFn<[](const auto& help, const auto& defaultChainParams, const auto& testnetChainParams, const auto& testnet4ChainParams, const auto& signetChainParams) { return help.Format(defaultChainParams->GetConsensus().defaultAssumeValid.GetHex(), testnetChainParams->GetConsensus().defaultAssumeValid.GetHex(), testnet4ChainParams->GetConsensus().defaultAssumeValid.GetHex(), signetChainParams->GetConsensus().defaultAssumeValid.GetHex()); }>;

} // namespace settings

#endif // BITCOIN_NODE_CHAINSTATEMANAGER_SETTINGS_H
