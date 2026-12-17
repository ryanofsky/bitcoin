// Copyright (c) 2025 The Bitcoin Core developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or http://www.opensource.org/licenses/mit-license.php.

#include <common/args.h>
#include <common/setting.h>
#include <test/util/common.h>
#include <test/util/setting_types.h>
#include <test/util/setup_common.h>
#include <tinyformat.h>
#include <uint256.h>
#include <univalue.h>
#include <util/fs.h>
#include <util/strencodings.h>
#include <util/string.h>

#include <boost/test/unit_test.hpp>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <variant>
#include <vector>

using common::Disabled;
using common::Enabled;
using common::Setting;
using common::SettingOptions;
using common::SettingsValue;
using common::Unset;

template <typename T>
class SettingTest
{
public:
    using S = Setting<"-s", T, SettingOptions{.legacy = true}, "help">;

    SettingTest()
    {
        S::Register(m_args);
    }

    SettingTest& AddArg(std::string arg)
    {
        m_argv.push_back(std::move(arg));
        return *this;
    }

    SettingTest& Parse()
    {
        std::vector<const char*> argv;
        argv.reserve(m_argv.size());
        for (const auto& arg : m_argv) argv.push_back(arg.c_str());
        std::string error;
        bool result = m_args.ParseParameters(argv.size(), argv.data(), error);
        BOOST_CHECK_EQUAL(result, true);
        BOOST_CHECK_EQUAL(error, "");
        return *this;
    }

    SettingTest& Force(const std::string& name, const SettingsValue& value)
    {
        m_args.LockSettings([&](common::Settings& s) { s.forced_settings[name] = value; });
        return *this;
    }

    T Get()
    {
        return S::Get(m_args);
    }

    SettingsValue Value()
    {
        return S::Value(m_args);
    }

private:
    ArgsManager m_args;
    std::vector<std::string> m_argv{"unused"};
};

BOOST_FIXTURE_TEST_SUITE(setting_tests, BasicTestingSetup)

BOOST_AUTO_TEST_CASE(GetOptional)
{
    BOOST_CHECK_EQUAL(SettingTest<std::optional<int>>{}.Parse().Get(), std::nullopt);
    BOOST_CHECK_EQUAL(SettingTest<std::optional<int>>{}.AddArg("-s=3").Parse().Get(), 3);
    BOOST_CHECK_EQUAL(SettingTest<std::optional<int>>{}.AddArg("-s=3").Parse().Value().write(), "\"3\"");
    BOOST_CHECK_EQUAL(SettingTest<std::optional<int>>{}.AddArg("-nos=1").Parse().Get(), 0);
    BOOST_CHECK_EQUAL(SettingTest<std::optional<int>>{}.AddArg("-nos").Parse().Get(), 0);

    BOOST_CHECK(!SettingTest<std::optional<Enabled>>{}.Parse().Get());
    BOOST_CHECK(!SettingTest<std::optional<Enabled>>{}.AddArg("-s=3").Parse().Get());
    BOOST_CHECK(!SettingTest<std::optional<Enabled>>{}.AddArg("-nos=1").Parse().Get());
    BOOST_CHECK(!SettingTest<std::optional<Enabled>>{}.AddArg("-nos").Parse().Get());
    BOOST_CHECK(SettingTest<std::optional<Enabled>>{}.AddArg("-s").Force("s", true).Get());

    BOOST_CHECK(!SettingTest<std::optional<Disabled>>{}.Parse().Get());
    BOOST_CHECK(!SettingTest<std::optional<Disabled>>{}.AddArg("-s=3").Parse().Get());
    BOOST_CHECK(SettingTest<std::optional<Disabled>>{}.AddArg("-nos=1").Parse().Get());
    BOOST_CHECK(SettingTest<std::optional<Disabled>>{}.AddArg("-nos").Parse().Get());

    BOOST_CHECK(SettingTest<std::optional<Unset>>{}.Parse().Get());
    BOOST_CHECK(!SettingTest<std::optional<Unset>>{}.AddArg("-s=3").Parse().Get());
    BOOST_CHECK(!SettingTest<std::optional<Unset>>{}.AddArg("-nos=1").Parse().Get());
    BOOST_CHECK(!SettingTest<std::optional<Unset>>{}.AddArg("-nos").Parse().Get());
}

BOOST_AUTO_TEST_CASE(FormatHelp)
{
    using S1 = Setting<"-s", int, SettingOptions{.legacy = true}, "help args(%i, %i)">::HelpArgs<10, 20>;
    BOOST_CHECK_EQUAL(S1::Help(), "help args(10, 20)");

    using S2 = Setting<"-s", int, SettingOptions{.legacy = true}, "help default=%i arg=%i">
        ::Default<10>
        ::HelpFn<[](const auto& help, const auto& arg) { return help.Format(help.DefaultValue(), arg); }>;
    BOOST_CHECK_EQUAL(S2::Help(20), "help default=10 arg=20");
}

//! Format a retrieved setting value as a string, so values of any type can be
//! compared and printed.
template <typename T>
std::string FormatValue(const T& value)
{
    if constexpr (std::is_same_v<T, bool>) {
        return value ? "true" : "false";
    } else if constexpr (std::is_integral_v<T>) {
        // Format with tinyformat so 8-bit integers are printed as numbers.
        return strprintf("%d", value);
    } else if constexpr (std::is_same_v<T, std::string>) {
        return "\"" + value + "\"";
    } else if constexpr (std::is_same_v<T, fs::path>) {
        return "path(" + fs::PathToString(value) + ")";
    } else if constexpr (std::is_same_v<T, Enabled>) {
        return "Enabled";
    } else if constexpr (std::is_same_v<T, Disabled>) {
        return "Disabled";
    } else if constexpr (std::is_same_v<T, Unset>) {
        return "Unset";
    } else if constexpr (requires { value.has_value(); }) {
        return value ? FormatValue(*value) : "nullopt";
    } else if constexpr (requires { value.valueless_by_exception(); }) {
        return std::visit([](const auto& alt) { return FormatValue(alt); }, value);
    } else {
        std::string result{"["};
        for (const auto& elem : value) result += FormatValue(elem) + ",";
        return result + "]";
    }
}

//! Call a function retrieving a setting and return a string describing the
//! value it returned or the exception it threw.
std::string Retrieve(const auto& fn)
{
    try {
        return FormatValue(fn());
    } catch (const std::exception& e) {
        return std::string{"exception("} + e.what() + ")";
    }
}

//! Legacy setting with the given type.
template <typename T>
using Legacy = Setting<"-s", T, SettingOptions{.legacy = true}>;

//! Check that retrieving a legacy setting through the Setting class gives the
//! same result as converting the stored value with the corresponding
//! conversion function, for every type and every form of retrieval.
void CheckLegacyConversions(const ArgsManager& args, const std::string& desc)
{
    auto check{[&](const char* what, const std::string& setting, const std::string& converted) {
        BOOST_CHECK_MESSAGE(setting == converted, strprintf("%s: %s: Setting returned %s, conversion function returned %s", desc, what, setting, converted));
    }};
#define CHECK_SAME(setting_expr, converted_expr) \
    check(#converted_expr, Retrieve([&] { return setting_expr; }), Retrieve([&] { return converted_expr; }))

    const SettingsValue value{args.GetSetting("-s")};

    CHECK_SAME(Legacy<std::string>::Get(args), SettingToString(value).value_or(""));
    CHECK_SAME(Legacy<std::string>::Get(args, "default"), SettingToString(value).value_or("default"));
    CHECK_SAME(Legacy<std::optional<std::string>>::Get(args), SettingToString(value));
    CHECK_SAME(Legacy<std::optional<std::string>>::Get(args, "default"), SettingToString(value).value_or("default"));

    CHECK_SAME(Legacy<int64_t>::Get(args), SettingTo<int64_t>(value).value_or(0));
    CHECK_SAME(Legacy<int64_t>::Get(args, 7), SettingTo<int64_t>(value).value_or(7));
    CHECK_SAME(Legacy<std::optional<int64_t>>::Get(args), SettingTo<int64_t>(value));
    CHECK_SAME(Legacy<std::optional<int64_t>>::Get(args, 7), SettingTo<int64_t>(value).value_or(7));

    CHECK_SAME(Legacy<int>::Get(args), SettingTo<int>(value).value_or(0));
    CHECK_SAME(Legacy<std::optional<int>>::Get(args), SettingTo<int>(value));
    CHECK_SAME(Legacy<uint8_t>::Get(args, uint8_t{7}), SettingTo<uint8_t>(value).value_or(uint8_t{7}));
    CHECK_SAME(Legacy<std::optional<uint16_t>>::Get(args), SettingTo<uint16_t>(value));

    CHECK_SAME(Legacy<bool>::Get(args), SettingToBool(value).value_or(false));
    CHECK_SAME(Legacy<bool>::Get(args, true), SettingToBool(value).value_or(true));
    CHECK_SAME(Legacy<std::optional<bool>>::Get(args), SettingToBool(value));
    CHECK_SAME(Legacy<std::optional<bool>>::Get(args, true), SettingToBool(value).value_or(true));

    CHECK_SAME(Legacy<fs::path>::Get(args), SettingToPath(value).value_or(fs::path{}));
    CHECK_SAME(Legacy<fs::path>::Get(args, fs::path{"default"}), SettingToPath(value).value_or(fs::path{"default"}));

    CHECK_SAME(!Legacy<Unset>::Value(args).isNull(), !value.isNull());
    CHECK_SAME(Legacy<Unset>::Value(args).isFalse(), value.isFalse());

    // The As<> accessor retrieves the same values as a setting declared with
    // the type.
    CHECK_SAME(Legacy<std::vector<std::string>>::As<std::string>::Get(args, "default"), SettingToString(value).value_or("default"));
    CHECK_SAME(Legacy<std::string>::As<bool>::Get(args), SettingToBool(value).value_or(false));
    CHECK_SAME(Legacy<std::string>::As<std::optional<int64_t>>::Get(args), SettingTo<int64_t>(value));
#undef CHECK_SAME
}

// Check that legacy settings are retrieved with the conversions that the
// ArgsManager GetArg(), GetIntArg(), GetBoolArg() and GetPathArg() methods
// applied before they were replaced by the Setting class.
BOOST_AUTO_TEST_CASE(LegacyConversions)
{
    // Command line arguments.
    const std::vector<std::vector<std::string>> command_lines{
        {},
        {"-s"},
        {"-s="},
        {"-s=0"},
        {"-s=1"},
        {"-s=2"},
        {"-s=-3"},
        {"-s=99999999999"},
        {"-s=abc"},
        {"-s=1abc"},
        {"-s=true"},
        {"-s=yes"},
        {"-s=dir/file"},
        {"-s=dir/"},
        {"-nos"},
        {"-nos=0"},
        {"-nos=1"},
        {"-nos=abc"},
        {"-s=a", "-s=b"},
        {"-s=1", "-s=0"},
        {"-s=a", "-nos"},
        {"-s=a", "-nos", "-s=b"},
        {"-nos", "-s=a", "-s="},
    };
    for (const auto& command_line : command_lines) {
        ArgsManager args;
        Legacy<std::string>::Register(args);
        std::vector<const char*> argv{"unused"};
        for (const auto& arg : command_line) argv.push_back(arg.c_str());
        std::string error;
        BOOST_REQUIRE(args.ParseParameters(argv.size(), argv.data(), error));
        CheckLegacyConversions(args, "command line " + util::Join(command_line, " "));
    }

    // Values of every JSON type, which can be present in settings.json files.
    for (const char* json : {
             "null", "true", "false", "0", "1", "5", "-5", "1.5", "99999999999",
             R"("")", R"("0")", R"("1")", R"("abc")", R"("dir/file")",
             "[]", "[null]", "[5]", "[true, false]", R"(["a", "b"])", R"([null, "a"])", R"(["a", 5])", R"([["a"]])",
             "{}", R"({"a": "b"})"}) {
        SettingsValue value;
        BOOST_REQUIRE(value.read(json));
        ArgsManager args;
        Legacy<std::string>::Register(args);
        args.LockSettings([&](common::Settings& settings) { settings.rw_settings["s"] = value; });
        CheckLegacyConversions(args, strprintf("settings.json value %s", json));
    }
}

//! Checked setting with the given type: a setting declared without the legacy
//! option, whose values are checked when they are parsed.
template <typename T>
using Checked = Setting<"-s", T>;

//! Register setting S, read an optional configuration file and parse a command
//! line, then return a string describing the value that S::Get() returns, the
//! parse error, or the exception thrown.
template <typename S>
std::string ParseAndGet(const std::vector<std::string>& command_line, const std::string& config = "")
{
    struct TestArgsManager : ArgsManager {
        using ArgsManager::ReadConfigStream;
    };
    TestArgsManager args;
    S::Register(args);
    std::string error;
    if (!config.empty()) {
        std::istringstream stream{config};
        if (!args.ReadConfigStream(stream, "file", error)) return "error(" + error + ")";
    }
    std::vector<const char*> argv{"unused"};
    for (const auto& arg : command_line) argv.push_back(arg.c_str());
    if (!args.ParseParameters(argv.size(), argv.data(), error)) return "error(" + error + ")";
    return Retrieve([&] { return S::Get(args); });
}

// Check which syntax each type of checked setting accepts, and what value is
// retrieved for it.
BOOST_AUTO_TEST_CASE(CheckedSyntax)
{
    // bool settings accept -s, -s=0, -s=1, and negation.
    BOOST_CHECK_EQUAL(ParseAndGet<Checked<bool>>({}), "false");
    BOOST_CHECK_EQUAL(ParseAndGet<Checked<bool>>({"-s"}), "true");
    BOOST_CHECK_EQUAL(ParseAndGet<Checked<bool>>({"-s=1"}), "true");
    BOOST_CHECK_EQUAL(ParseAndGet<Checked<bool>>({"-s=0"}), "false");
    BOOST_CHECK_EQUAL(ParseAndGet<Checked<bool>>({"-nos"}), "false");
    BOOST_CHECK_EQUAL(ParseAndGet<Checked<bool>>({"-nos=1"}), "false");
    BOOST_CHECK_EQUAL(ParseAndGet<Checked<bool>>({"-nos=0"}), "error(Cannot negate -s at the same time as setting a value ('0').)");
    BOOST_CHECK_EQUAL(ParseAndGet<Checked<bool>>({"-s=2"}), "error(Cannot set -s value to '2'. It must be set to 0 or 1.)");
    BOOST_CHECK_EQUAL(ParseAndGet<Checked<bool>>({"-s=true"}), "error(Cannot set -s value to 'true'. It must be set to 0 or 1.)");
    BOOST_CHECK_EQUAL(ParseAndGet<Checked<bool>>({"-s=yes"}), "error(Cannot set -s value to 'yes'. It must be set to 0 or 1.)");
    // Later values override earlier ones.
    BOOST_CHECK_EQUAL(ParseAndGet<Checked<bool>>({"-s=1", "-s=0"}), "false");
    BOOST_CHECK_EQUAL(ParseAndGet<Checked<bool>>({"-nos", "-s"}), "true");

    // Integer settings require an integer value in the range of the type.
    BOOST_CHECK_EQUAL(ParseAndGet<Checked<int64_t>>({}), "0");
    BOOST_CHECK_EQUAL(ParseAndGet<Checked<int64_t>>({"-s=5"}), "5");
    BOOST_CHECK_EQUAL(ParseAndGet<Checked<int64_t>>({"-s=-5"}), "-5");
    BOOST_CHECK_EQUAL(ParseAndGet<Checked<int64_t>>({"-s=99999999999"}), "99999999999");
    BOOST_CHECK_EQUAL(ParseAndGet<Checked<int64_t>>({"-nos"}), "0");
    BOOST_CHECK_EQUAL(ParseAndGet<Checked<int64_t>>({"-s"}), "error(Cannot set -s with no value. Please specify value with -s=value. It must be set to an integer.)");
    BOOST_CHECK_EQUAL(ParseAndGet<Checked<int64_t>>({"-s=abc"}), "error(Cannot set -s value to 'abc'. It must be set to an integer.)");
    BOOST_CHECK_EQUAL(ParseAndGet<Checked<int64_t>>({"-s=5abc"}), "error(Cannot set -s value to '5abc'. It must be set to an integer.)");
    BOOST_CHECK_EQUAL(ParseAndGet<Checked<int64_t>>({"-s=1.5"}), "error(Cannot set -s value to '1.5'. It must be set to an integer.)");
    BOOST_CHECK_EQUAL(ParseAndGet<Checked<uint8_t>>({"-s=255"}), "255");
    BOOST_CHECK_EQUAL(ParseAndGet<Checked<uint8_t>>({"-s=256"}), "error(Cannot set -s value to '256'. It must be set to an integer.)");
    BOOST_CHECK_EQUAL(ParseAndGet<Checked<uint8_t>>({"-s=-1"}), "error(Cannot set -s value to '-1'. It must be set to an integer.)");
    BOOST_CHECK_EQUAL(ParseAndGet<Checked<int>>({"-s=99999999999"}), "error(Cannot set -s value to '99999999999'. It must be set to an integer.)");

    // String settings require a value and accept any value.
    BOOST_CHECK_EQUAL(ParseAndGet<Checked<std::string>>({}), "\"\"");
    BOOST_CHECK_EQUAL(ParseAndGet<Checked<std::string>>({"-s=abc"}), "\"abc\"");
    BOOST_CHECK_EQUAL(ParseAndGet<Checked<std::string>>({"-s=0"}), "\"0\"");
    BOOST_CHECK_EQUAL(ParseAndGet<Checked<std::string>>({"-nos"}), "\"\"");
    BOOST_CHECK_EQUAL(ParseAndGet<Checked<std::string>>({"-s"}), "error(Cannot set -s with no value. Please specify value with -s=value. It must be set to a string.)");
    BOOST_CHECK_EQUAL(ParseAndGet<Checked<std::string>>({"-nos=abc"}), "error(Cannot negate -s at the same time as setting a value ('abc').)");

    // Path settings are normalized like legacy path settings.
    BOOST_CHECK_EQUAL(ParseAndGet<Checked<fs::path>>({}), "path()");
    BOOST_CHECK_EQUAL(ParseAndGet<Checked<fs::path>>({"-s=dir/file"}), "path(" + fs::PathToString(fs::path{"dir"} / "file") + ")");
    BOOST_CHECK_EQUAL(ParseAndGet<Checked<fs::path>>({"-s=dir/"}), "path(dir)");
    BOOST_CHECK_EQUAL(ParseAndGet<Checked<fs::path>>({"-nos"}), "path()");

    // std::optional settings accept the same syntax as the wrapped type and
    // are nullopt when the setting is not specified.
    BOOST_CHECK_EQUAL(ParseAndGet<Checked<std::optional<bool>>>({}), "nullopt");
    BOOST_CHECK_EQUAL(ParseAndGet<Checked<std::optional<bool>>>({"-s"}), "true");
    BOOST_CHECK_EQUAL(ParseAndGet<Checked<std::optional<bool>>>({"-nos"}), "false");
    BOOST_CHECK_EQUAL(ParseAndGet<Checked<std::optional<int64_t>>>({}), "nullopt");
    BOOST_CHECK_EQUAL(ParseAndGet<Checked<std::optional<int64_t>>>({"-s=5"}), "5");
    BOOST_CHECK_EQUAL(ParseAndGet<Checked<std::optional<int64_t>>>({"-nos"}), "0");
    BOOST_CHECK_EQUAL(ParseAndGet<Checked<std::optional<int64_t>>>({"-s=abc"}), "error(Cannot set -s value to 'abc'. It must be set to an integer.)");
    BOOST_CHECK_EQUAL(ParseAndGet<Checked<std::optional<std::string>>>({}), "nullopt");
    BOOST_CHECK_EQUAL(ParseAndGet<Checked<std::optional<std::string>>>({"-nos"}), "\"\"");

    // Negation can be disallowed.
    using NoNegation = Setting<"-s", int64_t, SettingOptions{.allow_disabled = false}>;
    BOOST_CHECK_EQUAL(ParseAndGet<NoNegation>({"-s=5"}), "5");
    BOOST_CHECK_EQUAL(ParseAndGet<NoNegation>({"-nos"}), "error(Negating of -s is meaningless and therefore forbidden)");
}

// Check that an empty value unsets a checked setting, so it is retrieved as if
// it was not specified, and that this overrides lower priority values.
BOOST_AUTO_TEST_CASE(CheckedUnset)
{
    BOOST_CHECK_EQUAL(ParseAndGet<Checked<bool>>({"-s="}), "false");
    BOOST_CHECK_EQUAL(ParseAndGet<Checked<int64_t>>({"-s="}), "0");
    BOOST_CHECK_EQUAL(ParseAndGet<Checked<std::string>>({"-s="}), "\"\"");
    BOOST_CHECK_EQUAL(ParseAndGet<Checked<std::optional<int64_t>>>({"-s="}), "nullopt");
    BOOST_CHECK_EQUAL(ParseAndGet<Checked<std::optional<std::string>>>({"-s="}), "nullopt");

    // The default value is returned for a setting which is unset.
    using WithDefault = Setting<"-s", int64_t, SettingOptions{}, "help (default: %d)">::Default<7>;
    BOOST_CHECK_EQUAL(ParseAndGet<WithDefault>({}), "7");
    BOOST_CHECK_EQUAL(ParseAndGet<WithDefault>({"-s="}), "7");
    BOOST_CHECK_EQUAL(ParseAndGet<WithDefault>({"-s=5"}), "5");
    BOOST_CHECK_EQUAL(ParseAndGet<WithDefault>({"-nos"}), "0");

    // An empty value overrides earlier values and the configuration file.
    BOOST_CHECK_EQUAL(ParseAndGet<Checked<std::optional<int64_t>>>({"-s=5", "-s="}), "nullopt");
    BOOST_CHECK_EQUAL(ParseAndGet<Checked<std::optional<int64_t>>>({"-s=", "-s=5"}), "5");
    BOOST_CHECK_EQUAL(ParseAndGet<Checked<std::optional<int64_t>>>({}, "s=5\n"), "5");
    BOOST_CHECK_EQUAL(ParseAndGet<Checked<std::optional<int64_t>>>({"-s="}, "s=5\n"), "nullopt");
    BOOST_CHECK_EQUAL(ParseAndGet<WithDefault>({"-s="}, "s=5\n"), "7");
    BOOST_CHECK_EQUAL(ParseAndGet<Checked<std::optional<int64_t>>>({}, "s=\n"), "nullopt");
}

// Check that code can set values of settings through their declarations.
BOOST_AUTO_TEST_CASE(SoftSetAndForceSet)
{
    ArgsManager args;
    Legacy<bool>::Register(args);
    // A soft set only has an effect if the setting has no value.
    BOOST_CHECK(Legacy<bool>::SoftSet(args, true));
    BOOST_CHECK_EQUAL(Legacy<bool>::Get(args), true);
    BOOST_CHECK(!Legacy<bool>::SoftSet(args, false));
    BOOST_CHECK_EQUAL(Legacy<bool>::Get(args), true);
    // A forced set overrides the value, and values are stored the way they
    // would be written on the command line.
    Legacy<bool>::ForceSet(args, false);
    BOOST_CHECK_EQUAL(Legacy<bool>::Get(args), false);
    BOOST_CHECK_EQUAL(Legacy<bool>::Value(args).write(), "\"0\"");
    Legacy<std::optional<int64_t>>::ForceSet(args, 5);
    BOOST_CHECK_EQUAL(Legacy<std::optional<int64_t>>::Get(args), 5);
    Legacy<std::string>::ForceSet(args, "str");
    BOOST_CHECK_EQUAL(Legacy<std::string>::Get(args), "str");
    Legacy<fs::path>::ForceSet(args, fs::path{"dir"} / "file");
    BOOST_CHECK(Legacy<fs::path>::Get(args) == fs::path{"dir"} / "file");

    // Values of checked settings are parsed when they are set.
    ArgsManager checked_args;
    Checked<int64_t>::Register(checked_args);
    BOOST_CHECK(Checked<int64_t>::SoftSet(checked_args, 5));
    BOOST_CHECK_EQUAL(Checked<int64_t>::Value(checked_args).write(), "5");
    BOOST_CHECK_EQUAL(Checked<int64_t>::Get(checked_args), 5);
}

// Check that values of checked settings in configuration files are checked
// like command line values.
BOOST_AUTO_TEST_CASE(CheckedConfig)
{
    BOOST_CHECK_EQUAL(ParseAndGet<Checked<bool>>({}, "s=1\n"), "true");
    BOOST_CHECK_EQUAL(ParseAndGet<Checked<bool>>({}, "nos=1\n"), "false");
    BOOST_CHECK_EQUAL(ParseAndGet<Checked<bool>>({}, "s=yes\n"), "error(Cannot set -s value to 'yes'. It must be set to 0 or 1.)");
    BOOST_CHECK_EQUAL(ParseAndGet<Checked<int64_t>>({}, "s=abc\n"), "error(Cannot set -s value to 'abc'. It must be set to an integer.)");
    // The command line overrides the configuration file.
    BOOST_CHECK_EQUAL(ParseAndGet<Checked<int64_t>>({"-s=6"}, "s=5\n"), "6");

    // A checked setting can only be assigned once in a section of the
    // configuration file. Legacy settings ignore assignments after the first.
    BOOST_CHECK_EQUAL(ParseAndGet<Checked<int64_t>>({}, "s=5\ns=6\n"), "error(Multiple values specified for -s in same section of config file (found in file).)");
    BOOST_CHECK_EQUAL(ParseAndGet<Checked<int64_t>>({}, "s=5\ns=5\n"), "error(Multiple values specified for -s in same section of config file (found in file).)");
    BOOST_CHECK_EQUAL(ParseAndGet<Checked<int64_t>>({}, "s=5\nnos=1\n"), "error(Multiple values specified for -s in same section of config file (found in file).)");
    BOOST_CHECK_EQUAL(ParseAndGet<Checked<int64_t>>({}, "s=5\n[main]\ns=6\n"), "5");
    // Legacy settings can only be assigned once too, unless they are lists,
    // or are declared as unused, which does not say whether they are lists.
    struct UnusedSetting {
        static void Register(ArgsManager& args) { Legacy<common::Unused>::Register(args); }
        static std::string Get(const ArgsManager&) { return "parsed"; }
    };
    BOOST_CHECK_EQUAL(ParseAndGet<Legacy<int64_t>>({}, "s=5\ns=6\n"), "error(Multiple values specified for -s in same section of config file (found in file).)");
    BOOST_CHECK_EQUAL(ParseAndGet<Legacy<std::vector<std::string>>>({}, "s=a\ns=b\n"), "[\"a\",\"b\",]");
    BOOST_CHECK_EQUAL(ParseAndGet<UnusedSetting>({}, "s=a\ns=b\n"), "\"parsed\"");
}

// Check retrieval of checked settings whose stored values did not come from
// the command line or a configuration file.
BOOST_AUTO_TEST_CASE(CheckedStoredValues)
{
    // Values from the settings.json file are stored without being parsed. They
    // are retrieved if they have the right JSON type, or are strings that
    // would be valid on the command line, and are an error otherwise.
    auto get_json{[](const char* json, const auto& get) {
        SettingsValue value;
        BOOST_REQUIRE(value.read(json));
        ArgsManager args;
        Checked<std::optional<std::string>>::Register(args);
        args.LockSettings([&](common::Settings& settings) { settings.rw_settings["s"] = value; });
        return Retrieve([&] { return get(args); });
    }};
    auto get_bool{[](const ArgsManager& args) { return Checked<bool>::Get(args); }};
    auto get_int{[](const ArgsManager& args) { return Checked<std::optional<int64_t>>::Get(args); }};
    auto get_uint8{[](const ArgsManager& args) { return Checked<uint8_t>::Get(args); }};
    auto get_str{[](const ArgsManager& args) { return Checked<std::optional<std::string>>::Get(args); }};
    BOOST_CHECK_EQUAL(get_json("true", get_bool), "true");
    BOOST_CHECK_EQUAL(get_json("false", get_bool), "false");
    BOOST_CHECK_EQUAL(get_json("null", get_bool), "false");
    BOOST_CHECK_EQUAL(get_json("1", get_bool), "exception(Invalid value 1 for setting -s. It must be set to 0 or 1.)");
    BOOST_CHECK_EQUAL(get_json(R"("1")", get_bool), "true");
    BOOST_CHECK_EQUAL(get_json(R"("0")", get_bool), "false");
    BOOST_CHECK_EQUAL(get_json(R"("yes")", get_bool), "exception(Invalid value \"yes\" for setting -s. It must be set to 0 or 1.)");
    BOOST_CHECK_EQUAL(get_json(R"("")", get_bool), "exception(Invalid value \"\" for setting -s. It must be set to 0 or 1.)");
    BOOST_CHECK_EQUAL(get_json("5", get_int), "5");
    BOOST_CHECK_EQUAL(get_json("false", get_int), "0");
    BOOST_CHECK_EQUAL(get_json("null", get_int), "nullopt");
    BOOST_CHECK_EQUAL(get_json("true", get_int), "exception(Invalid value true for setting -s. It must be set to an integer.)");
    BOOST_CHECK_EQUAL(get_json("1.5", get_int), "exception(Invalid value 1.5 for setting -s. It must be set to an integer.)");
    BOOST_CHECK_EQUAL(get_json(R"("5")", get_int), "5");
    BOOST_CHECK_EQUAL(get_json(R"("abc")", get_int), "exception(Invalid value \"abc\" for setting -s. It must be set to an integer.)");
    BOOST_CHECK_EQUAL(get_json("255", get_uint8), "255");
    BOOST_CHECK_EQUAL(get_json("256", get_uint8), "exception(Invalid value 256 for setting -s. It must be set to an integer.)");
    BOOST_CHECK_EQUAL(get_json(R"("abc")", get_str), "\"abc\"");
    // An empty string in the settings file is an empty string, not an unset
    // setting like an empty value on the command line.
    BOOST_CHECK_EQUAL(get_json(R"("")", get_str), "\"\"");
    BOOST_CHECK_EQUAL(get_json("null", get_str), "nullopt");
    BOOST_CHECK_EQUAL(get_json("5", get_str), "exception(Invalid value 5 for setting -s. It must be set to a string.)");

    // Values written to a settings.json file and read back are retrieved the
    // same way.
    {
        ArgsManager args;
        args.ForceSetArg("-datadir", fs::PathToString(m_path_root));
        args.LockSettings([&](common::Settings& settings) {
            settings.rw_settings["flag"] = true;
            settings.rw_settings["number"] = 5;
            settings.rw_settings["text"] = "abc";
        });
        BOOST_CHECK(args.WriteSettingsFile());
    }
    {
        using Flag = Setting<"-flag", bool>;
        using Number = Setting<"-number", int64_t>;
        using Text = Setting<"-text", std::string>;
        ArgsManager args;
        Flag::Register(args);
        Number::Register(args);
        Text::Register(args);
        args.ForceSetArg("-datadir", fs::PathToString(m_path_root));
        BOOST_CHECK(args.ReadSettingsFile());
        BOOST_CHECK_EQUAL(Flag::Get(args), true);
        BOOST_CHECK_EQUAL(Number::Get(args), 5);
        BOOST_CHECK_EQUAL(Text::Get(args), "abc");
    }

    // Reading a settings.json file with a value that is not valid for a
    // registered checked setting fails, so the error is reported at startup.
    {
        using Number = Setting<"-number", int64_t>;
        using Flag = Setting<"-flag", bool>;
        ArgsManager args;
        Number::Register(args);
        Flag::Register(args);
        args.ForceSetArg("-datadir", fs::PathToString(m_path_root));
        args.LockSettings([&](common::Settings& settings) {
            settings.rw_settings["number"] = "abc";
            settings.rw_settings["flag"] = 5;
        });
        BOOST_CHECK(args.WriteSettingsFile());
        std::vector<std::string> errors;
        BOOST_CHECK(!args.ReadSettingsFile(&errors));
        BOOST_REQUIRE_EQUAL(errors.size(), 2U);
        BOOST_CHECK(errors[0].starts_with("Invalid value 5 for setting flag in settings file"));
        BOOST_CHECK(errors[0].ends_with("It must be set to 0 or 1."));
        BOOST_CHECK(errors[1].starts_with("Invalid value \"abc\" for setting number in settings file"));
        BOOST_CHECK(errors[1].ends_with("It must be set to an integer."));
    }

    // Strings that code sets with ForceSetArg and SoftSetArg are parsed like
    // command line values.
    {
        ArgsManager args;
        Checked<bool>::Register(args);
        args.ForceSetArg("-s", "1");
        BOOST_CHECK_EQUAL(Checked<bool>::Value(args).write(), "true");
        BOOST_CHECK_EQUAL(Checked<bool>::Get(args), true);
        args.ForceSetArg("-s", "0");
        BOOST_CHECK_EQUAL(Checked<bool>::Get(args), false);
        BOOST_CHECK_EXCEPTION(args.ForceSetArg("-s", "yes"), std::logic_error, HasReason("Bug: Can't set -s to 'yes'. Cannot set -s value to 'yes'. It must be set to 0 or 1."));
    }
    {
        ArgsManager args;
        Checked<bool>::Register(args);
        BOOST_CHECK(args.SoftSetArg("-s", "1"));
        BOOST_CHECK_EQUAL(Checked<bool>::Get(args), true);
        BOOST_CHECK(!args.SoftSetArg("-s", "0"));
        BOOST_CHECK_EQUAL(Checked<bool>::Get(args), true);
    }
    {
        ArgsManager args;
        Checked<int64_t>::Register(args);
        BOOST_CHECK(args.SoftSetArg("-s", "5"));
        BOOST_CHECK_EQUAL(Checked<int64_t>::Get(args), 5);
    }

    // Values of checked settings are stored with their type.
    {
        ArgsManager args;
        Checked<bool>::Register(args);
        const char* argv[]{"unused", "-s"};
        std::string error;
        BOOST_REQUIRE(args.ParseParameters(2, argv, error));
        BOOST_CHECK(Checked<bool>::Value(args).isTrue());
    }
}

// Check syntax accepted by checked list settings.
BOOST_AUTO_TEST_CASE(CheckedList)
{
    using StringList = Checked<std::vector<std::string>>;
    BOOST_CHECK_EQUAL(ParseAndGet<StringList>({}), "[]");
    BOOST_CHECK_EQUAL(ParseAndGet<StringList>({"-s=a"}), "[\"a\",]");
    BOOST_CHECK_EQUAL(ParseAndGet<StringList>({"-s=a", "-s=b"}), "[\"a\",\"b\",]");
    BOOST_CHECK_EQUAL(ParseAndGet<StringList>({"-s"}), "error(Cannot set -s with no value. Please specify value with -s=value. It must be set to a string.)");
    // Negating a list clears values specified before.
    BOOST_CHECK_EQUAL(ParseAndGet<StringList>({"-s=a", "-nos"}), "[]");
    BOOST_CHECK_EQUAL(ParseAndGet<StringList>({"-s=a", "-nos", "-s=b"}), "[\"b\",]");
    // An empty value is an empty element.
    BOOST_CHECK_EQUAL(ParseAndGet<StringList>({"-s=a", "-s=", "-s=b"}), "[\"a\",\"\",\"b\",]");
    // Command line values are listed before configuration file values, and
    // negating on the command line discards configuration file values.
    BOOST_CHECK_EQUAL(ParseAndGet<StringList>({"-s=a"}, "s=b\ns=c\n"), "[\"a\",\"b\",\"c\",]");
    BOOST_CHECK_EQUAL(ParseAndGet<StringList>({"-nos"}, "s=b\n"), "[]");

    // Each value has to be valid for the element type.
    using IntList = Checked<std::vector<int64_t>>;
    BOOST_CHECK_EQUAL(ParseAndGet<IntList>({"-s=1", "-s=2"}), "[1,2,]");
    BOOST_CHECK_EQUAL(ParseAndGet<IntList>({"-s=1", "-s=abc"}), "error(Cannot set -s value to 'abc'. It must be set to an integer.)");
    BOOST_CHECK_EQUAL(ParseAndGet<IntList>({}, "s=1\ns=abc\n"), "error(Cannot set -s value to 'abc'. It must be set to an integer.)");
    // A list setting can be assigned more than once in a configuration file.
    BOOST_CHECK_EQUAL(ParseAndGet<IntList>({}, "s=1\ns=2\n"), "[1,2,]");

    // An optional list is nullopt when not specified, and empty when negated.
    // An empty value unsets it.
    using OptionalList = Checked<std::optional<std::vector<std::string>>>;
    BOOST_CHECK_EQUAL(ParseAndGet<OptionalList>({}), "nullopt");
    BOOST_CHECK_EQUAL(ParseAndGet<OptionalList>({"-nos"}), "[]");
    BOOST_CHECK_EQUAL(ParseAndGet<OptionalList>({"-s=a"}), "[\"a\",]");
    BOOST_CHECK_EQUAL(ParseAndGet<OptionalList>({"-s=a", "-s="}), "nullopt");
    BOOST_CHECK_EQUAL(ParseAndGet<OptionalList>({"-s=a", "-s=", "-s=b"}), "[\"b\",]");
    // An empty value also discards values from lower priority sources, and
    // not values from higher priority ones.
    BOOST_CHECK_EQUAL(ParseAndGet<OptionalList>({"-s="}, "s=b\n"), "nullopt");
    BOOST_CHECK_EQUAL(ParseAndGet<OptionalList>({"-s=", "-s=a"}, "s=b\n"), "[\"a\",]");
    BOOST_CHECK_EQUAL(ParseAndGet<OptionalList>({"-s=a"}, "s=\ns=b\n"), "[\"a\",\"b\",]");
    BOOST_CHECK_EQUAL(ParseAndGet<OptionalList>({"-s=a"}, "s=b\ns=\n"), "[\"a\",]");
    BOOST_CHECK_EQUAL(ParseAndGet<OptionalList>({"-nos", "-s="}, "s=b\n"), "nullopt");

    // A list of optional elements gets a nullopt element for an empty value.
    using ListOfOptional = Checked<std::vector<std::optional<std::string>>>;
    BOOST_CHECK_EQUAL(ParseAndGet<ListOfOptional>({"-s=a", "-s=", "-s=b"}), "[\"a\",nullopt,\"b\",]");
    BOOST_CHECK_EQUAL(ParseAndGet<ListOfOptional>({"-s=a", "-nos"}), "[]");

    // The default value is returned if the list is not specified.
    using WithDefault = Setting<"-s", std::vector<std::string>>::DefaultFn<[] { return std::vector<std::string>{"x"}; }>;
    BOOST_CHECK_EQUAL(ParseAndGet<WithDefault>({}), "[\"x\",]");
    BOOST_CHECK_EQUAL(ParseAndGet<WithDefault>({"-s=a"}), "[\"a\",]");
    BOOST_CHECK_EQUAL(ParseAndGet<WithDefault>({"-nos"}), "[]");
}

// Check syntax accepted by checked std::variant settings.
BOOST_AUTO_TEST_CASE(CheckedVariant)
{
    // Setting that can be specified with or without a value.
    using EnabledOrString = Checked<std::variant<Enabled, std::string>>;
    BOOST_CHECK_EQUAL(ParseAndGet<EnabledOrString>({}), "\"\"");
    BOOST_CHECK_EQUAL(ParseAndGet<EnabledOrString>({"-s"}), "Enabled");
    BOOST_CHECK_EQUAL(ParseAndGet<EnabledOrString>({"-s=abc"}), "\"abc\"");
    BOOST_CHECK_EQUAL(ParseAndGet<EnabledOrString>({"-s=1"}), "\"1\"");
    BOOST_CHECK_EQUAL(ParseAndGet<EnabledOrString>({"-s="}), "\"\"");
    BOOST_CHECK_EQUAL(ParseAndGet<EnabledOrString>({"-nos"}), "\"\"");

    // Setting that also distinguishes negation and being unset.
    using AllStates = Checked<std::variant<Unset, Enabled, Disabled, std::string>>;
    BOOST_CHECK_EQUAL(ParseAndGet<AllStates>({}), "Unset");
    BOOST_CHECK_EQUAL(ParseAndGet<AllStates>({"-s"}), "Enabled");
    BOOST_CHECK_EQUAL(ParseAndGet<AllStates>({"-nos"}), "Disabled");
    BOOST_CHECK_EQUAL(ParseAndGet<AllStates>({"-s=abc"}), "\"abc\"");
    BOOST_CHECK_EQUAL(ParseAndGet<AllStates>({"-s=abc", "-s="}), "Unset");
    BOOST_CHECK_EQUAL(ParseAndGet<AllStates>({"-s="}, "s=abc\n"), "Unset");

    // Setting that can be specified without a value, or with a number.
    using EnabledOrInt = Checked<std::variant<Enabled, int64_t>>;
    BOOST_CHECK_EQUAL(ParseAndGet<EnabledOrInt>({}), "0");
    BOOST_CHECK_EQUAL(ParseAndGet<EnabledOrInt>({"-s"}), "Enabled");
    BOOST_CHECK_EQUAL(ParseAndGet<EnabledOrInt>({"-s=1"}), "1");
    BOOST_CHECK_EQUAL(ParseAndGet<EnabledOrInt>({"-nos"}), "0");
    BOOST_CHECK_EQUAL(ParseAndGet<EnabledOrInt>({"-s=abc"}), "error(Cannot set -s value to 'abc'. It must be specified without a value or set to an integer.)");

    // Values go to the first alternative that can parse them.
    using IntOrString = Checked<std::variant<int64_t, std::string>>;
    BOOST_CHECK_EQUAL(ParseAndGet<IntOrString>({"-s=5"}), "5");
    BOOST_CHECK_EQUAL(ParseAndGet<IntOrString>({"-s=abc"}), "\"abc\"");
    BOOST_CHECK_EQUAL(ParseAndGet<IntOrString>({"-s"}), "error(Cannot set -s with no value. Please specify value with -s=value. It must be set to an integer or set to a string.)");

    // A variant that can only be negated needs negation, and can't be given
    // a value.
    using DisabledOrUnset = Checked<std::variant<Unset, Disabled>>;
    BOOST_CHECK_EQUAL(ParseAndGet<DisabledOrUnset>({}), "Unset");
    BOOST_CHECK_EQUAL(ParseAndGet<DisabledOrUnset>({"-nos"}), "Disabled");
    BOOST_CHECK_EQUAL(ParseAndGet<DisabledOrUnset>({"-s=abc"}), "error(Cannot set -s value to 'abc'. It must be left unset or negated.)");

    // Setting where negation is a state of its own, different from an empty
    // string.
    using DisabledOrString = Checked<std::variant<Disabled, std::string>>;
    BOOST_CHECK_EQUAL(ParseAndGet<DisabledOrString>({}), "\"\"");
    BOOST_CHECK_EQUAL(ParseAndGet<DisabledOrString>({"-nos"}), "Disabled");
    BOOST_CHECK_EQUAL(ParseAndGet<DisabledOrString>({"-s=abc"}), "\"abc\"");
    BOOST_CHECK_EQUAL(ParseAndGet<DisabledOrString>({"-s="}), "\"\"");

    // A default value is returned for a setting that is not specified, so
    // the Unset alternative is only retrieved from settings without one.
    using UnsetOrString = std::variant<Unset, Enabled, std::string>;
    using WithDefault = Setting<"-s", UnsetOrString>::DefaultFn<[] { return UnsetOrString{std::string{"default"}}; }>;
    BOOST_CHECK_EQUAL(ParseAndGet<Checked<UnsetOrString>>({}), "Unset");
    BOOST_CHECK_EQUAL(ParseAndGet<WithDefault>({}), "\"default\"");
    BOOST_CHECK_EQUAL(ParseAndGet<WithDefault>({"-s=abc", "-s="}), "\"default\"");
    BOOST_CHECK_EQUAL(ParseAndGet<WithDefault>({"-s"}), "Enabled");

    // Variants can be list elements and optional.
    using VariantList = Checked<std::vector<std::variant<Enabled, std::string>>>;
    BOOST_CHECK_EQUAL(ParseAndGet<VariantList>({"-s", "-s=abc"}), "[Enabled,\"abc\",]");
    using OptionalVariant = Checked<std::optional<std::variant<Enabled, std::string>>>;
    BOOST_CHECK_EQUAL(ParseAndGet<OptionalVariant>({}), "nullopt");
    BOOST_CHECK_EQUAL(ParseAndGet<OptionalVariant>({"-s"}), "Enabled");
}

// Check that a legacy setting is not affected by checks, and accepts the same
// values as a setting registered with ArgsManager::AddArg.
BOOST_AUTO_TEST_CASE(LegacyNotChecked)
{
    BOOST_CHECK_EQUAL(ParseAndGet<Legacy<bool>>({"-s=yes"}), "false");
    BOOST_CHECK_EQUAL(ParseAndGet<Legacy<bool>>({"-nos=0"}), "true");
    BOOST_CHECK_EQUAL(ParseAndGet<Legacy<int64_t>>({"-s=abc"}), "0");
    BOOST_CHECK_EQUAL(ParseAndGet<Legacy<std::string>>({"-s"}), "\"\"");
    BOOST_CHECK_EQUAL(ParseAndGet<Legacy<std::optional<std::string>>>({"-s="}), "\"\"");
}

//! Register setting S and parse one command line argument, then return a
//! string with the JSON value that was stored for the setting and the value
//! that S::Get() returns, or the parse error.
template <typename S>
std::string StoreAndGet(const char* arg)
{
    ArgsManager args;
    S::Register(args);
    std::vector<const char*> argv{"unused"};
    if (arg) argv.push_back(arg);
    std::string error;
    if (!args.ParseParameters(argv.size(), argv.data(), error)) return "error(" + error + ")";
    return S::Value(args).write() + " " + Retrieve([&] { return S::Get(args); });
}

//! Check what a legacy setting and a checked setting of type T store and
//! return for a command line argument.
template <typename T>
void CheckRow(const char* arg, const std::string& legacy, const std::string& checked)
{
    BOOST_TEST_CONTEXT("argument " << (arg ? arg : "(none)")) {
        BOOST_CHECK_EQUAL(StoreAndGet<Legacy<T>>(arg), legacy);
        BOOST_CHECK_EQUAL(StoreAndGet<Checked<T>>(arg), checked);
    }
}

// Table of the same command line arguments applied to each basic setting
// type, showing the JSON value stored and the value retrieved for a legacy
// setting (first string) and for a checked setting (second string). This lists
// every difference between legacy and checked parsing of a single argument.
BOOST_AUTO_TEST_CASE(SyntaxTable)
{
    // bool settings
    CheckRow<bool>(nullptr, "null false", "null false");
    CheckRow<bool>("-nos", "false false", "false false");
    CheckRow<bool>("-nos=", "false false", "error(Cannot negate -s at the same time as setting a value ('').)");
    CheckRow<bool>("-nos=0", "true true", "error(Cannot negate -s at the same time as setting a value ('0').)");
    CheckRow<bool>("-nos=1", "false false", "false false");
    CheckRow<bool>("-nos=2", "false false", "error(Cannot negate -s at the same time as setting a value ('2').)");
    CheckRow<bool>("-nos=abc", "true true", "error(Cannot negate -s at the same time as setting a value ('abc').)");
    CheckRow<bool>("-s", "\"\" true", "true true");
    CheckRow<bool>("-s=", "\"\" true", "null false");
    CheckRow<bool>("-s=0", "\"0\" false", "false false");
    CheckRow<bool>("-s=1", "\"1\" true", "true true");
    CheckRow<bool>("-s=2", "\"2\" true", "error(Cannot set -s value to '2'. It must be set to 0 or 1.)");
    CheckRow<bool>("-s=abc", "\"abc\" false", "error(Cannot set -s value to 'abc'. It must be set to 0 or 1.)");

    // integer settings
    CheckRow<int64_t>(nullptr, "null 0", "null 0");
    CheckRow<int64_t>("-nos", "false 0", "false 0");
    CheckRow<int64_t>("-nos=", "false 0", "error(Cannot negate -s at the same time as setting a value ('').)");
    CheckRow<int64_t>("-nos=0", "true 1", "error(Cannot negate -s at the same time as setting a value ('0').)");
    CheckRow<int64_t>("-nos=1", "false 0", "false 0");
    CheckRow<int64_t>("-nos=2", "false 0", "error(Cannot negate -s at the same time as setting a value ('2').)");
    CheckRow<int64_t>("-nos=abc", "true 1", "error(Cannot negate -s at the same time as setting a value ('abc').)");
    CheckRow<int64_t>("-s", "\"\" 0", "error(Cannot set -s with no value. Please specify value with -s=value. It must be set to an integer.)");
    CheckRow<int64_t>("-s=", "\"\" 0", "null 0");
    CheckRow<int64_t>("-s=0", "\"0\" 0", "0 0");
    CheckRow<int64_t>("-s=1", "\"1\" 1", "1 1");
    CheckRow<int64_t>("-s=2", "\"2\" 2", "2 2");
    CheckRow<int64_t>("-s=abc", "\"abc\" 0", "error(Cannot set -s value to 'abc'. It must be set to an integer.)");

    // string settings
    CheckRow<std::string>(nullptr, "null \"\"", "null \"\"");
    CheckRow<std::string>("-nos", "false \"0\"", "false \"\"");
    CheckRow<std::string>("-nos=", "false \"0\"", "error(Cannot negate -s at the same time as setting a value ('').)");
    CheckRow<std::string>("-nos=0", "true \"1\"", "error(Cannot negate -s at the same time as setting a value ('0').)");
    CheckRow<std::string>("-nos=1", "false \"0\"", "false \"\"");
    CheckRow<std::string>("-nos=2", "false \"0\"", "error(Cannot negate -s at the same time as setting a value ('2').)");
    CheckRow<std::string>("-nos=abc", "true \"1\"", "error(Cannot negate -s at the same time as setting a value ('abc').)");
    CheckRow<std::string>("-s", "\"\" \"\"", "error(Cannot set -s with no value. Please specify value with -s=value. It must be set to a string.)");
    CheckRow<std::string>("-s=", "\"\" \"\"", "null \"\"");
    CheckRow<std::string>("-s=0", "\"0\" \"0\"", "\"0\" \"0\"");
    CheckRow<std::string>("-s=1", "\"1\" \"1\"", "\"1\" \"1\"");
    CheckRow<std::string>("-s=2", "\"2\" \"2\"", "\"2\" \"2\"");
    CheckRow<std::string>("-s=abc", "\"abc\" \"abc\"", "\"abc\" \"abc\"");

    // string list settings
    CheckRow<std::vector<std::string>>(nullptr, "null []", "null []");
    CheckRow<std::vector<std::string>>("-nos", "false []", "false []");
    CheckRow<std::vector<std::string>>("-nos=", "false []", "error(Cannot negate -s at the same time as setting a value ('').)");
    CheckRow<std::vector<std::string>>("-nos=0", "true [\"1\",]", "error(Cannot negate -s at the same time as setting a value ('0').)");
    CheckRow<std::vector<std::string>>("-nos=1", "false []", "false []");
    CheckRow<std::vector<std::string>>("-nos=2", "false []", "error(Cannot negate -s at the same time as setting a value ('2').)");
    CheckRow<std::vector<std::string>>("-nos=abc", "true [\"1\",]", "error(Cannot negate -s at the same time as setting a value ('abc').)");
    CheckRow<std::vector<std::string>>("-s", "\"\" [\"\",]", "error(Cannot set -s with no value. Please specify value with -s=value. It must be set to a string.)");
    CheckRow<std::vector<std::string>>("-s=", "\"\" [\"\",]", "null [\"\",]");
    CheckRow<std::vector<std::string>>("-s=0", "\"0\" [\"0\",]", "\"0\" [\"0\",]");
    CheckRow<std::vector<std::string>>("-s=1", "\"1\" [\"1\",]", "\"1\" [\"1\",]");
    CheckRow<std::vector<std::string>>("-s=2", "\"2\" [\"2\",]", "\"2\" [\"2\",]");
    CheckRow<std::vector<std::string>>("-s=abc", "\"abc\" [\"abc\",]", "\"abc\" [\"abc\",]");
}

//! Check that if arguments for a checked setting of type T are accepted when
//! they are parsed, retrieving the setting does not throw. Retrieval can only
//! throw for values that were not parsed, like values from settings.json.
template <typename T>
void CheckParsedValuesRetrieved()
{
    const std::vector<std::string> args{"-s", "-s=", "-s=0", "-s=1", "-s=2", "-s=-1", "-s=abc", "-s=99999999999999999999", "-nos", "-nos=1"};
    auto check{[](const std::vector<std::string>& command_line) {
        const std::string result{ParseAndGet<Checked<T>>(command_line)};
        BOOST_CHECK_MESSAGE(!result.starts_with("exception("), util::Join(command_line, " ") << ": " << result);
    }};
    check({});
    for (const auto& first : args) {
        check({first});
        for (const auto& second : args) check({first, second});
    }
}

BOOST_AUTO_TEST_CASE(ParsedValuesRetrieved)
{
    CheckParsedValuesRetrieved<bool>();
    CheckParsedValuesRetrieved<int64_t>();
    CheckParsedValuesRetrieved<uint8_t>();
    CheckParsedValuesRetrieved<std::string>();
    CheckParsedValuesRetrieved<fs::path>();
    CheckParsedValuesRetrieved<std::optional<bool>>();
    CheckParsedValuesRetrieved<std::optional<int>>();
    CheckParsedValuesRetrieved<std::optional<std::string>>();
    CheckParsedValuesRetrieved<std::vector<std::string>>();
    CheckParsedValuesRetrieved<std::vector<int>>();
    CheckParsedValuesRetrieved<std::vector<bool>>();
    CheckParsedValuesRetrieved<std::optional<std::vector<std::string>>>();
    CheckParsedValuesRetrieved<std::optional<std::vector<int>>>();
    CheckParsedValuesRetrieved<std::variant<Enabled, std::string>>();
    CheckParsedValuesRetrieved<std::variant<Disabled, std::string>>();
    CheckParsedValuesRetrieved<std::variant<Enabled, Disabled, int>>();
    CheckParsedValuesRetrieved<std::variant<Unset, Enabled, Disabled, std::string>>();
    CheckParsedValuesRetrieved<std::variant<Unset, int, std::string>>();
    CheckParsedValuesRetrieved<std::variant<Unset, Enabled, uint8_t>>();
    CheckParsedValuesRetrieved<std::optional<std::variant<Enabled, int>>>();
    CheckParsedValuesRetrieved<std::vector<std::variant<Enabled, std::string>>>();
    CheckParsedValuesRetrieved<std::vector<std::variant<Unset, Enabled, int>>>();
}

// Check that values which are not parsed, like values from settings.json, are
// converted and checked when a setting is retrieved, the same way values are
// when they are parsed.
BOOST_AUTO_TEST_CASE(CustomStoredValues)
{
    using AtLeastOne = Setting<"-s", int>::Check<[](int value) { return value < 1 ? "It must be at least 1." : ""; }>;
    using Hash = Setting<"-s", std::optional<example_types::BlockHash>>;
    using List = Setting<"-s", std::vector<int>>::Check<[](int value) { return value < 1 ? "It must be at least 1." : ""; }>;
    auto get_json{[](const char* json, const auto& get) {
        SettingsValue value;
        BOOST_REQUIRE(value.read(json));
        ArgsManager args;
        args.LockSettings([&](common::Settings& settings) { settings.rw_settings["s"] = value; });
        return Retrieve([&] { return get(args); });
    }};
    auto at_least_one{[](const ArgsManager& args) { return AtLeastOne::Get(args); }};
    auto hash{[](const ArgsManager& args) { return Hash::Get(args).has_value(); }};
    auto list{[](const ArgsManager& args) { return List::Get(args); }};
    BOOST_CHECK_EQUAL(get_json("5", at_least_one), "5");
    BOOST_CHECK_EQUAL(get_json("0", at_least_one), "exception(Invalid value 0 for setting -s. It must be at least 1.)");
    BOOST_CHECK_EQUAL(get_json(R"("0")", at_least_one), "exception(Invalid value \"0\" for setting -s. It must be at least 1.)");
    // A disabled setting is checked with the value it stands for, 0 here.
    BOOST_CHECK_EQUAL(get_json("false", at_least_one), "exception(Invalid value false for setting -s. It must be at least 1.)");
    BOOST_CHECK_EQUAL(get_json("[5, 0]", list), "exception(Invalid value 0 for setting -s. It must be at least 1.)");
    BOOST_CHECK_EQUAL(get_json("[5, 6]", list), "[5,6,]");
    BOOST_CHECK_EQUAL(get_json(R"("0000111122223333444455556666777788889999aaaabbbbccccddddeeeeffff")", hash), "true");
    BOOST_CHECK_EQUAL(get_json(R"("abc")", hash), "exception(Invalid value \"abc\" for setting -s. It must be set to a block hash.)");

    // A custom type can be disabled if its underlying type can, and
    // FromUnderlying() accepts the disabled value of the underlying type.
    // Otherwise disabling the setting is an error.
    {
        using Percent = Setting<"-s", example_types::Percent>;
        ArgsManager args;
        Percent::Register(args);
        const char* argv[]{"unused", "-nos"};
        std::string error;
        BOOST_CHECK(args.ParseParameters(2, argv, error));
        BOOST_CHECK_EQUAL(Percent::Get(args).value, 0);
    }
    {
        ArgsManager args;
        Hash::Register(args);
        const char* argv[]{"unused", "-nos"};
        std::string error;
        BOOST_CHECK(!args.ParseParameters(2, argv, error));
        BOOST_CHECK_EQUAL(error, "Negating of -s is meaningless and therefore forbidden");
    }
    // Disabling a list clears it, whatever its element type accepts.
    BOOST_CHECK_EQUAL(ParseAndGet<List>({"-s=5", "-nos"}), "[]");

    // The same values are rejected when they are parsed, including -nos,
    // which stands for 0.
    BOOST_CHECK_EQUAL(ParseAndGet<AtLeastOne>({"-s=0"}), "error(Cannot set -s value to '0'. It must be at least 1.)");
    BOOST_CHECK_EQUAL(ParseAndGet<AtLeastOne>({"-nos"}), "error(Negating of -s is meaningless and therefore forbidden)");
    BOOST_CHECK_EQUAL(ParseAndGet<List>({"-s=5", "-s=0"}), "error(Cannot set -s value to '0'. It must be at least 1.)");
    BOOST_CHECK_EQUAL(ParseAndGet<List>({"-s=5", "-s=6"}), "[5,6,]");
}

// Check the Range, Min and Max accessors, and that checks apply to -nofoo.
BOOST_AUTO_TEST_CASE(RangeChecks)
{
    using Count = Setting<"-s", int64_t>::Range<1, 64>;
    BOOST_CHECK_EQUAL(ParseAndGet<Count>({"-s=1"}), "1");
    BOOST_CHECK_EQUAL(ParseAndGet<Count>({"-s=64"}), "64");
    BOOST_CHECK_EQUAL(ParseAndGet<Count>({"-s=0"}), "error(Cannot set -s value to '0'. It must be between 1 and 64.)");
    BOOST_CHECK_EQUAL(ParseAndGet<Count>({"-s=65"}), "error(Cannot set -s value to '65'. It must be between 1 and 64.)");
    // -nofoo is 0, which the range excludes.
    BOOST_CHECK_EQUAL(ParseAndGet<Count>({"-nos"}), "error(Negating of -s is meaningless and therefore forbidden)");
    BOOST_CHECK_EQUAL(ParseAndGet<Count>({}, "s=100\n"), "error(Cannot set -s value to '100'. It must be between 1 and 64.)");

    using AtLeast = Setting<"-s", std::optional<int64_t>>::Min<1>;
    BOOST_CHECK_EQUAL(ParseAndGet<AtLeast>({"-s=99999"}), "99999");
    BOOST_CHECK_EQUAL(ParseAndGet<AtLeast>({"-s=0"}), "error(Cannot set -s value to '0'. It must be at least 1.)");
    using AtMost = Setting<"-s", uint32_t>::Max<1000>;
    BOOST_CHECK_EQUAL(ParseAndGet<AtMost>({"-s=0"}), "0");
    BOOST_CHECK_EQUAL(ParseAndGet<AtMost>({"-nos"}), "0");
    BOOST_CHECK_EQUAL(ParseAndGet<AtMost>({"-s=1001"}), "error(Cannot set -s value to '1001'. It must be at most 1000.)");
    // The type's own range is checked first.
    BOOST_CHECK_EQUAL(ParseAndGet<AtMost>({"-s=-1"}), "error(Cannot set -s value to '-1'. It must be set to an integer.)");

    // Durations are compared by count.
    using Hours = Setting<"-s", std::chrono::hours>::Range<0, 8760>;
    for (const auto& [arg, result] : std::vector<std::pair<const char*, std::string>>{
             {"-s=8760", ""}, {"-s=8761", "Cannot set -s value to '8761'. It must be between 0 and 8760."}}) {
        ArgsManager args;
        Hours::Register(args);
        const char* argv[]{"unused", arg};
        std::string error;
        BOOST_CHECK_EQUAL(args.ParseParameters(2, argv, error), result.empty());
        BOOST_CHECK_EQUAL(error, result);
        if (result.empty()) BOOST_CHECK_EQUAL(Hours::Get(args).count(), 8760);
    }

    // Checks combine, and the first error is reported.
    using Even = Setting<"-s", int64_t>::Range<0, 10>::Check<[](int64_t value) { return value % 2 ? "It must be even." : ""; }>;
    BOOST_CHECK_EQUAL(ParseAndGet<Even>({"-s=4"}), "4");
    BOOST_CHECK_EQUAL(ParseAndGet<Even>({"-s=3"}), "error(Cannot set -s value to '3'. It must be even.)");
    BOOST_CHECK_EQUAL(ParseAndGet<Even>({"-s=12"}), "error(Cannot set -s value to '12'. It must be between 0 and 10.)");

    // Values that were not parsed are checked when they are retrieved.
    ArgsManager args;
    args.LockSettings([&](common::Settings& settings) { settings.rw_settings["s"] = 100; });
    BOOST_CHECK_EXCEPTION(Count::Get(args), std::runtime_error, HasReason("Invalid value 100 for setting -s. It must be between 1 and 64."));
}

BOOST_AUTO_TEST_SUITE_END()
