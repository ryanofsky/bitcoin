// Copyright (c) The Bitcoin Core developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or https://opensource.org/license/mit.

#ifndef BITCOIN_INIT_COMMON_SETTINGS_H
#define BITCOIN_INIT_COMMON_SETTINGS_H

#include <common/setting.h>
#include <logging.h>

#include <string>
#include <vector>

namespace settings {

using Debug = common::Setting<
    "-debug=<category>", std::vector<std::string>, common::SettingOptions{.legacy = true},
    "Output debug and trace logging (default: -nodebug, supplying <category> is optional). "
        "If <category> is not supplied or if <category> is 1 or \"all\", output all debug logging. If <category> is 0 or \"none\", any other categories are ignored. Other valid values for <category> are: %s. This option can be specified multiple times to output multiple categories.">
    ::HelpFn<[](const auto& help) { return help.Format(LogInstance().LogCategoriesString()); }>
    ::Category<OptionsCategory::DEBUG_TEST>;

using PrintToConsole = common::Setting<
    "-printtoconsole", bool, common::SettingOptions{.legacy = true},
    "Send trace/debug info to console (default: 1 when no -daemon. To disable logging to file, set -nodebuglogfile)">
    ::Category<OptionsCategory::DEBUG_TEST>;

using LogRateLimit = common::Setting<
    "-logratelimit", bool, common::SettingOptions{.legacy = true},
    "Apply rate limiting to unconditional logging to mitigate disk-filling attacks (default: %u)">
    ::Default<BCLog::DEFAULT_LOGRATELIMIT>
    ::Category<OptionsCategory::DEBUG_TEST>;

} // namespace settings

#endif // BITCOIN_INIT_COMMON_SETTINGS_H
