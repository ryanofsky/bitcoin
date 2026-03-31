// Copyright (c) 2009-2010 Satoshi Nakamoto
// Copyright (c) 2009-present The Bitcoin Core developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or http://www.opensource.org/licenses/mit-license.php.

#include <bitcoin-build-config.h>
<<<<<<< HEAD
#include <wallet/init_settings.h>
||||||| parent of e0db70d48bf (scripted-diff: Replace AddArgs / GetArgs calls with Setting Register / Get calls)
=======
#include <init_settings.h>
#include <wallet/init_settings.h>
>>>>>>> e0db70d48bf (scripted-diff: Replace AddArgs / GetArgs calls with Setting Register / Get calls)

#include <common/args.h>
#include <init.h>
#include <interfaces/chain.h>
#include <interfaces/init.h>
#include <interfaces/wallet.h>
#include <net.h>
#include <node/context.h>
#include <node/interface_ui.h>
#include <outputtype.h>
#include <univalue.h>
#include <util/check.h>
#include <util/moneystr.h>
#include <util/translation.h>
#include <wallet/coincontrol.h>
#include <wallet/wallet.h>
#include <walletinitinterface.h>

using node::NodeContext;

namespace wallet {
class WalletInit : public WalletInitInterface
{
public:
    //! Was the wallet component compiled in.
    bool HasWalletSupport() const override {return true;}

    //! Return the wallets help message.
    void AddWalletOptions(ArgsManager& argsman) const override;

    //! Wallets parameter interaction
    bool ParameterInteraction() const override;

    //! Add wallets that should be opened to list of chain clients.
    void Construct(NodeContext& node) const override;
};

void WalletInit::AddWalletOptions(ArgsManager& argsman) const
{
<<<<<<< HEAD
    argsman.AddArg("-addresstype", strprintf("What type of addresses to use (%s, default: \"%s\")", FormatAllOutputTypes(), FormatOutputType(DEFAULT_ADDRESS_TYPE)), ArgsManager::ALLOW_ANY, OptionsCategory::WALLET);
    argsman.AddArg("-avoidpartialspends", strprintf("Group outputs by address, selecting many (possibly all) or none, instead of selecting on a per-output basis. Privacy is improved as addresses are mostly swept with fewer transactions and outputs are aggregated in clean change addresses. It may result in higher fees due to less optimal coin selection caused by this added limitation and possibly a larger-than-necessary number of inputs being used. Always enabled for wallets with \"avoid_reuse\" enabled, otherwise default: %u.", DEFAULT_AVOIDPARTIALSPENDS), ArgsManager::ALLOW_ANY, OptionsCategory::WALLET);
    argsman.AddArg("-changetype",
                   strprintf("What type of change to use (%s). Default is \"legacy\" when "
                   "-addresstype=legacy, else it is an implementation detail.", FormatAllOutputTypes()),
                   ArgsManager::ALLOW_ANY, OptionsCategory::WALLET);
    argsman.AddArg("-consolidatefeerate=<amt>", strprintf("The maximum feerate (in %s/kvB) at which transaction building may use more inputs than strictly necessary so that the wallet's UTXO pool can be reduced (default: %s).", CURRENCY_UNIT, FormatMoney(DEFAULT_CONSOLIDATE_FEERATE)), ArgsManager::ALLOW_ANY, OptionsCategory::WALLET);
    settings::DisableWallet::Register(argsman);
    argsman.AddArg("-discardfee=<amt>", strprintf("The fee rate (in %s/kvB) that indicates your tolerance for discarding change by adding it to the fee (default: %s). "
                                                                "Note: An output is discarded if it is dust at this rate, but we will always discard up to the dust relay fee and a discard fee above that is limited by the fee estimate for the longest target",
                                                              CURRENCY_UNIT, FormatMoney(DEFAULT_DISCARD_FEE)), ArgsManager::ALLOW_ANY, OptionsCategory::WALLET);
||||||| parent of e0db70d48bf (scripted-diff: Replace AddArgs / GetArgs calls with Setting Register / Get calls)
    argsman.AddArg("-addresstype", strprintf("What type of addresses to use (%s, default: \"%s\")", FormatAllOutputTypes(), FormatOutputType(DEFAULT_ADDRESS_TYPE)), ArgsManager::ALLOW_ANY, OptionsCategory::WALLET);
    argsman.AddArg("-avoidpartialspends", strprintf("Group outputs by address, selecting many (possibly all) or none, instead of selecting on a per-output basis. Privacy is improved as addresses are mostly swept with fewer transactions and outputs are aggregated in clean change addresses. It may result in higher fees due to less optimal coin selection caused by this added limitation and possibly a larger-than-necessary number of inputs being used. Always enabled for wallets with \"avoid_reuse\" enabled, otherwise default: %u.", DEFAULT_AVOIDPARTIALSPENDS), ArgsManager::ALLOW_ANY, OptionsCategory::WALLET);
    argsman.AddArg("-changetype",
                   strprintf("What type of change to use (%s). Default is \"legacy\" when "
                   "-addresstype=legacy, else it is an implementation detail.", FormatAllOutputTypes()),
                   ArgsManager::ALLOW_ANY, OptionsCategory::WALLET);
    argsman.AddArg("-consolidatefeerate=<amt>", strprintf("The maximum feerate (in %s/kvB) at which transaction building may use more inputs than strictly necessary so that the wallet's UTXO pool can be reduced (default: %s).", CURRENCY_UNIT, FormatMoney(DEFAULT_CONSOLIDATE_FEERATE)), ArgsManager::ALLOW_ANY, OptionsCategory::WALLET);
    argsman.AddArg("-disablewallet", "Do not load the wallet and disable wallet RPC calls", ArgsManager::ALLOW_ANY, OptionsCategory::WALLET);
    argsman.AddArg("-discardfee=<amt>", strprintf("The fee rate (in %s/kvB) that indicates your tolerance for discarding change by adding it to the fee (default: %s). "
                                                                "Note: An output is discarded if it is dust at this rate, but we will always discard up to the dust relay fee and a discard fee above that is limited by the fee estimate for the longest target",
                                                              CURRENCY_UNIT, FormatMoney(DEFAULT_DISCARD_FEE)), ArgsManager::ALLOW_ANY, OptionsCategory::WALLET);
=======
    AddressTypeSetting::Register(argsman);
    AvoidPartialSpendsSetting::Register(argsman);
    ChangeTypeSetting::Register(argsman);
    ConsolidateFeeRateSetting::Register(argsman);
    DisableWalletSetting::Register(argsman);
    DiscardFeeSetting::Register(argsman);
>>>>>>> e0db70d48bf (scripted-diff: Replace AddArgs / GetArgs calls with Setting Register / Get calls)

    FallbackFeeSetting::Register(argsman);
    KeyPoolSetting::Register(argsman);
    MaxApsFeeSetting::Register(argsman);
    MaxTxFeeSetting::Register(argsman);
    MaxfeerateSetting::Register(argsman);
    MinTxFeeSetting::Register(argsman);
#ifdef ENABLE_EXTERNAL_SIGNER
    SignerSetting::Register(argsman);
#endif
    SpendZeroConfChangeSetting::Register(argsman);
    TxConfirmTargetSetting::Register(argsman);
    WalletSetting::Register(argsman);
    WalletBroadcastSetting::Register(argsman);
    WalletDirSetting::Register(argsman);
#if HAVE_SYSTEM
    WalletNotifySetting::Register(argsman);
#endif
    WalletRbfSetting::Register(argsman);

    UnsafeSqliteSyncSetting::Register(argsman);

    WalletRejectLongChainsSetting::Register(argsman);
    WalletCrossChainSetting::Register(argsman);
}

bool WalletInit::ParameterInteraction() const
{
<<<<<<< HEAD
    if (settings::DisableWallet::Get(gArgs)) {
        for (const std::string& wallet : gArgs.GetArgs("-wallet")) {
||||||| parent of e0db70d48bf (scripted-diff: Replace AddArgs / GetArgs calls with Setting Register / Get calls)
    if (gArgs.GetBoolArg("-disablewallet", DEFAULT_DISABLE_WALLET)) {
        for (const std::string& wallet : gArgs.GetArgs("-wallet")) {
=======
    if (DisableWalletSetting::Get(gArgs)) {
        for (const std::string& wallet : WalletSetting::Get(gArgs)) {
>>>>>>> e0db70d48bf (scripted-diff: Replace AddArgs / GetArgs calls with Setting Register / Get calls)
            LogInfo("Parameter interaction: -disablewallet -> ignoring -wallet=%s", wallet);
        }

        return true;
    }

    if (BlocksOnlySetting::Get(gArgs, DEFAULT_BLOCKSONLY) && gArgs.SoftSetBoolArg("-walletbroadcast", false)) {
        LogInfo("Parameter interaction: -blocksonly=1 -> setting -walletbroadcast=0");
    }

    return true;
}

void WalletInit::Construct(NodeContext& node) const
{
    ArgsManager& args = *Assert(node.args);
<<<<<<< HEAD
    if (settings::DisableWallet::Get(args)) {
||||||| parent of e0db70d48bf (scripted-diff: Replace AddArgs / GetArgs calls with Setting Register / Get calls)
    if (args.GetBoolArg("-disablewallet", DEFAULT_DISABLE_WALLET)) {
=======
    if (DisableWalletSetting::Get(args)) {
>>>>>>> e0db70d48bf (scripted-diff: Replace AddArgs / GetArgs calls with Setting Register / Get calls)
        LogInfo("Wallet disabled!");
        return;
    }
    auto wallet_loader = node.init->makeWalletLoader(*node.chain);
    node.wallet_loader = wallet_loader.get();
    node.chain_clients.emplace_back(std::move(wallet_loader));
}
} // namespace wallet

const WalletInitInterface& g_wallet_init_interface = wallet::WalletInit();
