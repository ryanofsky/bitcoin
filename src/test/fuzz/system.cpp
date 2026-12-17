// Copyright (c) 2020-present The Bitcoin Core developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or http://www.opensource.org/licenses/mit-license.php.

#include <common/args.h>
#include <test/fuzz/FuzzedDataProvider.h>
#include <test/fuzz/fuzz.h>
#include <test/fuzz/util.h>
#include <test/util/setup_common.h>
#include <univalue.h>

#include <cstdint>
#include <set>
#include <string>
#include <vector>

namespace {
void initialize_system()
{
    static const auto testing_setup = MakeNoLogFileContext<>();
}

std::string GetArgumentName(const std::string& name)
{
    size_t idx = name.find('=');
    if (idx == std::string::npos) {
        idx = name.size();
    }
    return name.substr(0, idx);
}

FUZZ_TARGET(system, .init = initialize_system)
{
    FuzzedDataProvider fuzzed_data_provider(buffer.data(), buffer.size());
    ArgsManager args_manager{};
    std::vector<std::string> command_option_names;

    if (fuzzed_data_provider.ConsumeBool()) {
        SetupHelpOptions(args_manager);
    }

    LIMITED_WHILE (fuzzed_data_provider.ConsumeBool(), 3000) {
        CallOneOf(
            fuzzed_data_provider,
            [&] {
                args_manager.SelectConfigNetwork(fuzzed_data_provider.ConsumeRandomLengthString(16));
            },
            [&] {
                auto str_arg = fuzzed_data_provider.ConsumeRandomLengthString(16);
                auto str_value = fuzzed_data_provider.ConsumeRandomLengthString(16);
                args_manager.SoftSetArg(str_arg, str_value);
            },
            [&] {
                auto str_arg = fuzzed_data_provider.ConsumeRandomLengthString(16);
                auto str_value = fuzzed_data_provider.ConsumeRandomLengthString(16);
                args_manager.ForceSetArg(str_arg, str_value);
            },
            [&] {
                auto str_arg = fuzzed_data_provider.ConsumeRandomLengthString(16);
                auto f_value = fuzzed_data_provider.ConsumeBool();
                args_manager.SoftSetArg(str_arg, f_value ? "1" : "0");
            },
            [&] {
                const OptionsCategory options_category = fuzzed_data_provider.PickValueInArray<OptionsCategory>({OptionsCategory::OPTIONS, OptionsCategory::CONNECTION, OptionsCategory::WALLET, OptionsCategory::WALLET_DEBUG_TEST, OptionsCategory::ZMQ, OptionsCategory::DEBUG_TEST, OptionsCategory::CHAINPARAMS, OptionsCategory::NODE_RELAY, OptionsCategory::BLOCK_CREATION, OptionsCategory::RPC, OptionsCategory::GUI, OptionsCategory::COMMANDS, OptionsCategory::REGISTER_COMMANDS, OptionsCategory::CLI_COMMANDS, OptionsCategory::IPC, OptionsCategory::COMMAND_OPTIONS, OptionsCategory::HIDDEN});
                // Avoid hitting:
                // common/args.cpp:563: void ArgsManager::AddArg(const std::string &, const std::string &, const OptionsCategory &, const ArgInfo &): Assertion `ret.second' failed.
                const std::string argument_name = GetArgumentName(fuzzed_data_provider.ConsumeRandomLengthString(16));
                if (args_manager.IsArgKnown(argument_name)) {
                    return;
                }
                auto help = fuzzed_data_provider.ConsumeRandomLengthString(16);
                ArgInfo info;
                info.allow_disabled = fuzzed_data_provider.ConsumeBool();
                info.allow_enabled = fuzzed_data_provider.ConsumeBool();
                info.debug_only = fuzzed_data_provider.ConsumeBool();
                info.network_only = fuzzed_data_provider.ConsumeBool();
                info.sensitive = fuzzed_data_provider.ConsumeBool();
                args_manager.AddArg(argument_name, help, options_category, info);
                if (options_category == OptionsCategory::COMMAND_OPTIONS) {
                    command_option_names.push_back(argument_name);
                }
            },
            [&] {
                auto cmd = fuzzed_data_provider.ConsumeRandomLengthString(16);
                if (cmd.empty() || cmd[0] == '-' || cmd.find('=') != std::string::npos) return;
                if (args_manager.IsArgKnown(cmd)) return;
                auto help = fuzzed_data_provider.ConsumeRandomLengthString(16);
                std::set<std::string> options;
                for (const auto& opt : command_option_names) {
                    if (fuzzed_data_provider.ConsumeBool()) {
                        options.insert(opt);
                    }
                }
                args_manager.AddCommand(cmd, help, std::move(options));
            },
            [&] {
                // Avoid hitting:
                // common/args.cpp:563: void ArgsManager::AddArg(const std::string &, const std::string &, const OptionsCategory &, const ArgInfo &): Assertion `ret.second' failed.
                const std::vector<std::string> names = ConsumeRandomLengthStringVector(fuzzed_data_provider);
                std::vector<std::string> hidden_arguments;
                for (const std::string& name : names) {
                    const std::string hidden_argument = GetArgumentName(name);
                    if (args_manager.IsArgKnown(hidden_argument)) {
                        continue;
                    }
                    if (std::find(hidden_arguments.begin(), hidden_arguments.end(), hidden_argument) != hidden_arguments.end()) {
                        continue;
                    }
                    hidden_arguments.push_back(hidden_argument);
                }
                for (const std::string& hidden_argument : hidden_arguments) {
                    args_manager.AddArg(hidden_argument, "", OptionsCategory::HIDDEN);
                }
            },
            [&] {
                args_manager.ClearArgs();
                command_option_names.clear();
            },
            [&] {
                const std::vector<std::string> random_arguments = ConsumeRandomLengthStringVector(fuzzed_data_provider);
                std::vector<const char*> argv;
                argv.reserve(random_arguments.size());
                for (const std::string& random_argument : random_arguments) {
                    argv.push_back(random_argument.c_str());
                }
                try {
                    std::string error;
                    (void)args_manager.ParseParameters(argv.size(), argv.data(), error);
                } catch (const std::logic_error&) {
                }
            });
    }

    const std::string s1 = fuzzed_data_provider.ConsumeRandomLengthString(16);

    const common::SettingsValue setting{args_manager.GetSetting(s1)};
    (void)SettingTo<int64_t>(setting);
    (void)SettingToString(setting);
    (void)SettingToBool(setting);
    (void)args_manager.IsArgKnown(s1);
    (void)args_manager.GetSettingsList(s1);
    try {
        (void)args_manager.GetChainTypeString();
    } catch (const std::runtime_error&) {
    }
    (void)args_manager.GetHelpMessage();
    const auto command = args_manager.GetCommand();
    if (command) {
        (void)args_manager.CheckCommandOptions(command->command);
    }
    (void)args_manager.GetUnrecognizedSections();
    (void)args_manager.GetUnsuitableSectionOnlyArgs();
    (void)args_manager.IsArgSet(s1);

    (void)HelpRequested(args_manager);
}
} // namespace
