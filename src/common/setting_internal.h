// Copyright (c) 2024 The Bitcoin Core developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or http://www.opensource.org/licenses/mit-license.php.

#ifndef BITCOIN_COMMON_SETTING_INTERNAL_H
#define BITCOIN_COMMON_SETTING_INTERNAL_H

#include <common/args.h>
#include <common/settings.h>
#include <tinyformat.h>
#include <univalue.h>
#include <util/fs.h>
#include <util/strencodings.h>
#include <util/string.h>

#include <algorithm>
#include <chrono>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

namespace common {
namespace internal {
template <typename T>
struct RemoveOptional {
    using type = T;
};
template <typename U>
struct RemoveOptional<std::optional<U>> {
    using type = U;
};

//! Type the As accessor of a checked setting uses in place of the requested
//! type. It is not a setting type, so trying to retrieve the setting does not
//! compile, with an error naming this struct.
struct AsAccessorRequiresLegacySetting;

//! Struct and member types of a pointer to member.
template <typename T>
struct MemberTraits;
template <typename M, typename S>
struct MemberTraits<M S::*> {
    using member_t = M;
    using struct_t = S;
};

//! Type of the value a Field convert function accepts, which is the type of
//! its second parameter. The function can be a function pointer or a lambda
//! that is not generic.
template <typename F>
struct ConvertTraits : ConvertTraits<decltype(&F::operator())> {
};
template <typename M, typename A>
struct ConvertTraits<void (*)(M&, A)> {
    using arg_t = std::remove_cvref_t<A>;
};
template <typename C, typename M, typename A>
struct ConvertTraits<void (C::*)(M&, A) const> {
    using arg_t = std::remove_cvref_t<A>;
};

template <auto member, auto convert>
struct FieldSettingTypeImpl {
    using type = ConvertTraits<decltype(convert)>::arg_t;
};
template <auto member>
struct FieldSettingTypeImpl<member, nullptr> {
    using type = MemberTraits<decltype(member)>::member_t;
};
//! Default setting type of a Field.
template <auto member, auto convert>
using FieldSettingType = FieldSettingTypeImpl<member, convert>::type;

//! Traits of a Setting type parameter, which is either the type of the
//! setting or a Field binding it to a struct member.
template <typename T>
struct FieldTraits {
    using setting_t = T;
    //! Update() can't be called on settings that are not bound to a struct.
    struct struct_t;
    static constexpr bool is_field{false};
};
template <auto _member, auto _convert, typename T>
struct FieldTraits<Field<_member, _convert, T>> {
    using setting_t = T;
    using member_t = MemberTraits<decltype(_member)>::member_t;
    using struct_t = MemberTraits<decltype(_member)>::struct_t;
    static constexpr bool is_field{true};
    static constexpr auto member{_member};
    static constexpr auto convert{_convert};
};

//! Default value of a Field setting declared without one: the value the
//! member has in a default-constructed struct.
template <auto member>
struct FieldDefault {
    auto operator()() const { return typename MemberTraits<decltype(member)>::struct_t{}.*member; }
};
template <typename T>
constexpr bool IsFieldDefault{false};
template <auto member>
constexpr bool IsFieldDefault<FieldDefault<member>>{true};

//! Default value function to use for formatting the help string.
template <typename T, typename DefaultFn>
auto HelpDefault(DefaultFn default_fn)
{
    if constexpr (FieldTraits<T>::is_field && std::is_same_v<DefaultFn, std::nullptr_t>) {
        return FieldDefault<FieldTraits<T>::member>{};
    } else {
        return default_fn;
    }
}

//! Whether a format string has format specifiers.
constexpr bool HasFormatSpecifier(const char* str)
{
    for (; *str; ++str) {
        if (*str != '%') continue;
        if (str[1] != '%') return true;
        ++str;
    }
    return false;
}
constexpr bool HasFormatSpecifier(std::nullptr_t) { return false; }

inline std::string_view SettingName(std::string_view summary)
{
    return summary.substr(0, summary.find_first_of('='));
}

template <typename T, typename DefaultFn>
T ConstructDefault(DefaultFn default_fn)
{
    if constexpr (std::is_same_v<DefaultFn, std::nullptr_t>) {
        return T{};
    } else {
        return default_fn();
    }
}

template <auto _value>
struct Constant {
    static constexpr auto value = _value;
    using type = decltype(value);
    constexpr auto operator()() const { return value; }
};

template <typename T, auto help_str, typename DefaultFn>
struct HelpArg {
    DefaultFn default_fn;

    HelpArg(DefaultFn default_fn) : default_fn{std::move(default_fn)} {}
    auto DefaultValue() const
    {
        if constexpr (std::is_same_v<DefaultFn, std::nullptr_t>) {
            return T{};
        } else {
            return default_fn();
        }
    }
    std::string Format(const auto&... args) const
    {
        constexpr util::ConstevalFormatString<sizeof...(args)> fmt{help_str.value};
        return strprintf(fmt, args...);
    }
};

template <auto... args>
struct HelpFormat {
    auto operator()(const auto& help) const { return help.Format(args...); };
};

//! Default value in a form that can be formatted in a help string.
template <typename V>
auto HelpValue(const V& value)
{
    if constexpr (requires { SettingType<V>::ToUnderlying(value); }) {
        return SettingType<V>::ToUnderlying(value);
    } else if constexpr (requires { value.count(); }) {
        return value.count();
    } else {
        return value;
    }
}

template <typename T, auto help_str, typename HelpFn, typename DefaultFn>
std::string SettingHelp(HelpFn help_fn, DefaultFn default_fn, const auto&... args)
{
    std::string ret;
    if constexpr (std::is_same_v<decltype(help_str.value), std::nullptr_t>) {
        // No help string, so there is nothing to format, even if the setting
        // has a default value.
    } else if constexpr (!std::is_same_v<HelpFn, std::nullptr_t>) {
        ret = help_fn(HelpArg<T, help_str, DefaultFn>{default_fn}, args...);
    } else if constexpr (IsFieldDefault<DefaultFn> && !HasFormatSpecifier(help_str.value)) {
        // The default value is a struct member initializer and the help
        // string does not mention it.
        ret = help_str.value;
    } else if constexpr (!std::is_same_v<DefaultFn, std::nullptr_t>) {
        ret = strprintf(util::ConstevalFormatString<1>{help_str.value}, HelpValue(default_fn()));
    } else if constexpr (!std::is_same_v<decltype(help_str.value), std::nullptr_t>) {
        ret = help_str.value;
    }
    return ret;
}

//! Traits of a setting type, saying which syntax the type accepts on the
//! command line and in configuration files, and how stored JSON values are
//! converted to the type.
//!
//! - accept_disabled: whether the setting can be disabled (-nofoo). Disabled
//!   settings are stored as JSON false.
//! - accept_enabled: whether the setting can be enabled without a value (-foo).
//!   Settings enabled without a value are stored as JSON true.
//! - accept_unset: whether a default-constructed value of the type represents a
//!   setting that was not specified. If not, the setting needs to be declared
//!   with a default value.
//! - expected: description of valid values, for error messages.
//! - Parse(): converts a value specified with -foo=value to JSON, or returns
//!   nullopt if it is not valid for the type.
//! - Get(): converts stored JSON to the type, or returns false if the JSON
//!   value is not one that the type accepts.
//!
//! The legacy parameter is true for legacy settings (SettingOptions::legacy).
//! Legacy settings accept any syntax and store values as strings, so only
//! Get() is used for them, and everything legacy settings do differently
//! there is in a block marked "Legacy:".
template <typename T, bool legacy>
struct SettingTraits;

template <typename T>
std::string SettingExpected();

template <bool legacy>
struct SettingTraits<bool, legacy> {
    static constexpr bool accept_disabled{true};
    static constexpr bool accept_enabled{true};
    static constexpr bool accept_unset{true};
    static constexpr const char* expected{"set to 0 or 1"};
    static std::optional<SettingsValue> Parse(std::string_view value)
    {
        if (value == "0") return false;
        if (value == "1") return true;
        return std::nullopt;
    }
    static bool Get(const SettingsValue& setting, bool& out)
    {
        if constexpr (legacy) {
            // Legacy: any value is converted to a bool. Strings are
            // interpreted as integers, and are true if nonzero or empty.
            if (auto value{SettingToBool(setting)}) out = *value;
            return !setting.isNull();
        }
        // Stored strings are parsed like command line values. They can come
        // from the settings.json file, or from code setting values of
        // settings that are not registered.
        if (setting.isStr()) {
            const auto parsed{Parse(setting.get_str())};
            if (parsed) out = parsed->get_bool();
            return parsed.has_value();
        }
        if (!setting.isBool()) return false;
        out = setting.get_bool();
        return true;
    }
};

template <typename T, bool legacy>
    requires(std::is_integral_v<T> && !std::is_same_v<T, bool>)
struct SettingTraits<T, legacy> {
    static constexpr bool accept_disabled{true};
    static constexpr bool accept_enabled{false};
    static constexpr bool accept_unset{true};
    static constexpr const char* expected{"set to an integer"};
    static std::optional<SettingsValue> Parse(std::string_view value)
    {
        // Parsing as T rejects values that are out of range for the type.
        if (const auto parsed{ToIntegral<T>(value)}) return SettingsValue{*parsed};
        return std::nullopt;
    }
    static bool Get(const SettingsValue& setting, T& out)
    {
        if constexpr (legacy) {
            // Legacy: any value is converted to an integer. Strings that
            // are not numbers are 0, numbers followed by other characters
            // are accepted, and out of range values are clamped.
            if (auto value{SettingTo<T>(setting)}) out = *value;
            return !setting.isNull();
        }
        if (setting.isFalse()) {
            out = 0;
            return true;
        }
        // Stored strings are parsed like command line values. Stored numbers
        // can come from the settings.json file, so they are not known to be
        // integers in range either.
        if (!setting.isNum() && !setting.isStr()) return false;
        const auto parsed{ToIntegral<T>(setting.getValStr())};
        if (parsed) out = *parsed;
        return parsed.has_value();
    }
};

template <bool legacy>
struct SettingTraits<std::string, legacy> {
    static constexpr bool accept_disabled{true};
    static constexpr bool accept_enabled{false};
    static constexpr bool accept_unset{true};
    static constexpr const char* expected{"set to a string"};
    static std::optional<SettingsValue> Parse(std::string_view value) { return std::string{value}; }
    static bool Get(const SettingsValue& setting, std::string& out)
    {
        if constexpr (legacy) {
            // Legacy: any value is converted to a string. A disabled setting
            // is "0", not an empty string, and numbers and true are
            // converted too.
            if (auto value{SettingToString(setting)}) out = *value;
            return !setting.isNull();
        }
        if (setting.isFalse()) {
            out.clear();
            return true;
        }
        if (!setting.isStr()) return false;
        out = setting.get_str();
        return true;
    }
};

template <bool legacy>
struct SettingTraits<fs::path, legacy> {
    static constexpr bool accept_disabled{true};
    static constexpr bool accept_enabled{false};
    static constexpr bool accept_unset{true};
    static constexpr const char* expected{"set to a path"};
    static std::optional<SettingsValue> Parse(std::string_view value) { return std::string{value}; }
    static bool Get(const SettingsValue& setting, fs::path& out)
    {
        if constexpr (legacy) {
            // Legacy: numbers and true are converted to paths too.
            if (auto value{SettingToPath(setting)}) out = *value;
            return !setting.isNull();
        }
        if (!setting.isFalse() && !setting.isStr()) return false;
        // Paths are normalized the same way for legacy settings.
        out = SettingToPath(setting).value_or(fs::path{});
        return true;
    }
};

//! std::chrono durations are specified as an integer number of the
//! duration's units.
template <typename Rep, typename Period, bool legacy>
struct SettingTraits<std::chrono::duration<Rep, Period>, legacy> {
    using duration_t = std::chrono::duration<Rep, Period>;
    using Count = SettingTraits<Rep, legacy>;
    static constexpr bool accept_disabled{Count::accept_disabled};
    static constexpr bool accept_enabled{Count::accept_enabled};
    static constexpr bool accept_unset{Count::accept_unset};
    static constexpr const char* expected{Count::expected};
    static std::optional<SettingsValue> Parse(std::string_view value) { return Count::Parse(value); }
    static bool Get(const SettingsValue& setting, duration_t& out)
    {
        Rep count{};
        if (!Count::Get(setting, count)) return false;
        out = duration_t{count};
        return true;
    }
};

//! Type for a setting which does not accept any value.
template <bool legacy>
struct SettingTraits<Unset, legacy> {
    static constexpr bool accept_disabled{false};
    static constexpr bool accept_enabled{false};
    static constexpr bool accept_unset{true};
    static constexpr const char* expected{"left unset"};
    static std::optional<SettingsValue> Parse(std::string_view) { return std::nullopt; }
    static bool Get(const SettingsValue& setting, Unset&) { return setting.isNull(); }
};

//! Type for a setting which can only be enabled without a value (-foo).
template <bool legacy>
struct SettingTraits<Enabled, legacy> {
    static constexpr bool accept_disabled{false};
    static constexpr bool accept_enabled{true};
    static constexpr bool accept_unset{false};
    static constexpr const char* expected{"specified without a value"};
    static std::optional<SettingsValue> Parse(std::string_view) { return std::nullopt; }
    static bool Get(const SettingsValue& setting, Enabled&) { return setting.isTrue(); }
};

//! Type for a setting which can only be disabled (-nofoo).
template <bool legacy>
struct SettingTraits<Disabled, legacy> {
    static constexpr bool accept_disabled{true};
    static constexpr bool accept_enabled{false};
    static constexpr bool accept_unset{false};
    static constexpr const char* expected{"negated"};
    static std::optional<SettingsValue> Parse(std::string_view) { return std::nullopt; }
    static bool Get(const SettingsValue& setting, Disabled&) { return setting.isFalse(); }
};

//! Type for retrieving the stored JSON value of a setting unchanged.
template <bool legacy>
struct SettingTraits<SettingsValue, legacy> {
    static constexpr const char* expected{"set to any value"};
    static bool Get(const SettingsValue& setting, SettingsValue& out)
    {
        out = setting;
        return true;
    }
};

//! std::optional accepts the same syntax as the type it wraps, and is nullopt
//! if the setting was not specified.
template <typename T, bool legacy>
struct SettingTraits<std::optional<T>, legacy> {
    static constexpr bool accept_disabled{SettingTraits<T, legacy>::accept_disabled};
    static constexpr bool accept_enabled{SettingTraits<T, legacy>::accept_enabled};
    static constexpr bool accept_unset{true};
    static std::string Expected() { return SettingExpected<T>(); }
    static std::optional<SettingsValue> Parse(std::string_view value) { return SettingTraits<T, legacy>::Parse(value); }
    static bool Get(const SettingsValue& setting, std::optional<T>& out)
    {
        T value{};
        if (!SettingTraits<T, legacy>::Get(setting, value)) return false;
        out = std::move(value);
        return true;
    }
};

//! Whether a setting type is a custom type, declared by specializing
//! SettingType.
template <typename T>
concept CustomSetting = requires { typename SettingType<T>::underlying; };

//! Whether a custom type can be disabled: like its underlying type, unless
//! it says otherwise.
template <typename T>
constexpr bool CustomAcceptDisabled{SettingTraits<typename SettingType<T>::underlying, false>::accept_disabled};
template <typename T>
    requires requires { SettingType<T>::accept_disabled; }
constexpr bool CustomAcceptDisabled<T>{SettingType<T>::accept_disabled};

//! Custom types accept the syntax of their underlying type, and values that
//! SettingType<T>::FromUnderlying() accepts.
template <CustomSetting T, bool legacy>
struct SettingTraits<T, legacy> {
    using underlying_t = typename SettingType<T>::underlying;
    using Underlying = SettingTraits<underlying_t, legacy>;
    static constexpr bool accept_disabled{CustomAcceptDisabled<T>};
    static constexpr bool accept_enabled{false};
    static constexpr bool accept_unset{std::is_default_constructible_v<T>};
    static std::string Expected()
    {
        if constexpr (requires { SettingType<T>::Expected(); }) {
            return SettingType<T>::Expected();
        } else {
            return SettingType<T>::expected;
        }
    }
    static std::optional<SettingsValue> Parse(std::string_view value)
    {
        std::optional<SettingsValue> parsed{Underlying::Parse(value)};
        underlying_t converted{};
        if (parsed && !(Underlying::Get(*parsed, converted) && SettingType<T>::FromUnderlying(converted))) parsed.reset();
        return parsed;
    }
    static bool Get(const SettingsValue& setting, T& out)
    {
        underlying_t value{};
        if (!Underlying::Get(setting, value)) return false;
        auto converted{SettingType<T>::FromUnderlying(value)};
        if (!converted) return false;
        out = std::move(*converted);
        return true;
    }
};

//! Description of the values a setting type accepts, for error messages.
template <typename T>
std::string SettingExpected()
{
    if constexpr (requires { SettingTraits<T, false>::Expected(); }) {
        return SettingTraits<T, false>::Expected();
    } else {
        return SettingTraits<T, false>::expected;
    }
}

//! Value of a setting type representing a setting that was not specified.
//! Only available if SettingTraits<T>::accept_unset is true.
template <typename T>
T SettingUnset()
{
    if constexpr (requires { SettingTraits<T, false>::Unset(); }) {
        return SettingTraits<T, false>::Unset();
    } else {
        return T{};
    }
}

//! std::variant accepts the syntax that any of its alternative types accept.
//! Each kind of input goes to the first alternative that accepts it:
//!
//! - A setting enabled without a value (-foo) is retrieved as the first
//!   alternative that can be enabled without a value, like Enabled.
//! - A disabled setting (-nofoo) is retrieved as the first alternative that
//!   can be disabled, like Disabled, or a string, which will be empty.
//! - A value (-foo=value) is retrieved as the first alternative that can
//!   parse it.
//! - A setting that was not specified is retrieved as the first alternative
//!   that has a value for unset settings, like Unset or std::optional.
//!
//! So std::variant<Enabled, std::string> can distinguish -foo from -foo=abc,
//! and std::variant<Enabled, Disabled, std::string> can also distinguish
//! -nofoo from an empty string.
//!
//! bool is not allowed as an alternative, because it would accept the values
//! 0 and 1 and make them ambiguous with number and string alternatives. Use
//! Enabled and Disabled instead.
template <typename... Ts, bool legacy>
struct SettingTraits<std::variant<Ts...>, legacy> {
    static_assert((!std::is_same_v<Ts, bool> && ...), "bool is not allowed in a std::variant setting type, use common::Enabled and common::Disabled instead.");
    static_assert(!legacy, "std::variant setting types are not supported for legacy settings, because legacy settings do not store which kind of value was specified.");
    using variant_t = std::variant<Ts...>;
    static constexpr bool accept_disabled{(SettingTraits<Ts, legacy>::accept_disabled || ...)};
    static constexpr bool accept_enabled{(SettingTraits<Ts, legacy>::accept_enabled || ...)};
    static constexpr bool accept_unset{(SettingTraits<Ts, legacy>::accept_unset || ...)};
    static std::string Expected()
    {
        // List what the alternatives expect, without repeats.
        std::vector<std::string> expected;
        for (const std::string& alt : {SettingExpected<Ts>()...}) {
            if (std::find(expected.begin(), expected.end(), alt) == expected.end()) expected.push_back(alt);
        }
        return util::Join(expected, " or ");
    }
    static std::optional<SettingsValue> Parse(std::string_view value)
    {
        std::optional<SettingsValue> parsed;
        ((parsed = SettingTraits<Ts, legacy>::Parse(value)) || ...);
        return parsed;
    }
    static bool Get(const SettingsValue& setting, variant_t& out)
    {
        return (GetAlternative<Ts>(setting, out) || ...);
    }
    static variant_t Unset()
    {
        std::optional<variant_t> ret;
        (UnsetAlternative<Ts>(ret) || ...);
        return *ret;
    }

private:
    template <typename T>
    static bool GetAlternative(const SettingsValue& setting, variant_t& out)
    {
        T value{};
        // Only use an alternative for the kind of input it accepts: a disabled
        // setting is stored as false and a setting without a value as true.
        if (setting.isFalse() && !SettingTraits<T, legacy>::accept_disabled) return false;
        if (setting.isTrue() && !SettingTraits<T, legacy>::accept_enabled) return false;
        if (!SettingTraits<T, legacy>::Get(setting, value)) return false;
        out = std::move(value);
        return true;
    }
    template <typename T>
    static bool UnsetAlternative(std::optional<variant_t>& out)
    {
        if constexpr (SettingTraits<T, legacy>::accept_unset) {
            out = variant_t{SettingUnset<T>()};
            return true;
        } else {
            return false;
        }
    }
};

//! std::vector is a list setting, which can be specified more than once.
//! Each value has to be valid for the element type, and disabling the setting
//! (-nofoo) clears the values specified before it.
template <typename T, bool legacy>
struct SettingTraits<std::vector<T>, legacy> {
    static constexpr bool is_list{true};
    static constexpr bool unset_resets{false};
    static constexpr bool accept_disabled{true};
    static constexpr bool accept_enabled{SettingTraits<T, legacy>::accept_enabled};
    static constexpr bool accept_unset{true};
    static std::string Expected() { return SettingExpected<T>(); }
    static std::optional<SettingsValue> Parse(std::string_view value) { return SettingTraits<T, legacy>::Parse(value); }
    //! Clear the list when the setting is disabled.
    static void Disable(std::vector<T>& out) { out.clear(); }
    //! Add one stored value to the list.
    static bool Append(const SettingsValue& setting, std::vector<T>& out)
    {
        if constexpr (legacy && std::is_same_v<T, std::string>) {
            // Legacy: elements of string lists are converted the way
            // ArgsManager::GetArgs() did, which unlike the conversion of
            // single strings throws if an element is null or a number.
            // Those can only come from a settings.json file.
            out.emplace_back(setting.isFalse() ? "0" : setting.isTrue() ? "1" : setting.get_str());
            return true;
        }
        if (!legacy && setting.isNull()) {
            // An empty value (-foo=) adds an element with the unset value
            // of the element type, like nullopt or an empty string.
            static_assert(legacy || SettingTraits<T, legacy>::accept_unset, "List element type has no value representing an empty element.");
            out.push_back(SettingUnset<T>());
            return true;
        }
        T value{};
        if (!SettingTraits<T, legacy>::Get(setting, value)) return false;
        out.push_back(std::move(value));
        return true;
    }
};

//! An optional list is nullopt if the setting was not specified, and an empty
//! list if it was disabled. An empty value (-foo=) unsets the list, discarding
//! values specified before it and values from lower priority sources.
template <typename T, bool legacy>
struct SettingTraits<std::optional<std::vector<T>>, legacy> {
    static constexpr bool is_list{true};
    static constexpr bool unset_resets{true};
    static constexpr bool accept_disabled{true};
    static constexpr bool accept_enabled{SettingTraits<T, legacy>::accept_enabled};
    static constexpr bool accept_unset{true};
    static std::string Expected() { return SettingExpected<T>(); }
    static std::optional<SettingsValue> Parse(std::string_view value) { return SettingTraits<T, legacy>::Parse(value); }
    static void Disable(std::optional<std::vector<T>>& out) { out.emplace(); }
    static bool Append(const SettingsValue& setting, std::optional<std::vector<T>>& out)
    {
        if (!legacy && setting.isNull()) {
            out.reset();
            return true;
        }
        const bool empty{!out};
        if (empty) out.emplace();
        const bool appended{SettingTraits<std::vector<T>, legacy>::Append(setting, *out)};
        if (empty && !appended) out.reset();
        return appended;
    }
};

//! Whether a setting type is a list.
template <typename T>
concept ListSetting = requires { SettingTraits<T, false>::is_list; };

//! Type of one value of a setting: the element type of a list, and the
//! wrapped type of an optional.
template <typename T>
struct ValueType {
    using type = T;
};
template <typename T>
struct ValueType<std::optional<T>> : ValueType<T> {
};
template <typename T>
struct ValueType<std::vector<T>> : ValueType<T> {
};

//! Return the number a range check compares: the value itself, or the count
//! of a std::chrono duration, in the duration's units.
constexpr auto RangeCount(const auto& value)
{
    if constexpr (requires { value.count(); }) {
        return value.count();
    } else {
        return value;
    }
}

//! Whether a < b, comparing integers of different types by value.
constexpr bool RangeLess(const auto& a, const auto& b)
{
    if constexpr (std::integral<std::remove_cvref_t<decltype(a)>> && std::integral<std::remove_cvref_t<decltype(b)>>) {
        return std::cmp_less(a, b);
    } else {
        return a < b;
    }
}

//! Check function for the Range, Min and Max accessors, rejecting values
//! below min or above max. A bound of nullptr is not checked.
template <auto min, auto max>
struct RangeCheck {
    std::string operator()(const auto& value) const
    {
        constexpr bool has_min{!std::is_same_v<decltype(min), std::nullptr_t>};
        constexpr bool has_max{!std::is_same_v<decltype(max), std::nullptr_t>};
        const auto count{RangeCount(value)};
        bool below{false}, above{false};
        if constexpr (has_min) below = RangeLess(count, min);
        if constexpr (has_max) above = RangeLess(max, count);
        if (!below && !above) return {};
        if constexpr (has_min && has_max) return strprintf("It must be between %d and %d.", min, max);
        if constexpr (has_min) return strprintf("It must be at least %d.", min);
        if constexpr (has_max) return strprintf("It must be at most %d.", max);
        return {};
    }
};

//! Check function running two check functions, returning the first error.
template <auto first, auto second>
struct ChainedCheck {
    std::string operator()(const auto& value) const
    {
        std::string error{first(value)};
        return error.empty() ? second(value) : error;
    }
};

//! Check function of a setting after adding check function add to its
//! current one.
template <auto current, auto add>
constexpr auto AddCheck()
{
    if constexpr (std::is_same_v<decltype(current), std::nullptr_t>) {
        return add;
    } else {
        return ChainedCheck<current, add>{};
    }
}

//! Parse a value specified for a setting of type T, and check it with the
//! setting's check function if it has one.
template <typename T, auto check_fn>
std::optional<SettingsValue> SettingParseValue(std::string_view value, std::string& error)
{
    std::optional<SettingsValue> parsed{SettingTraits<T, false>::Parse(value)};
    if constexpr (!std::is_same_v<decltype(check_fn), std::nullptr_t>) {
        using V = typename ValueType<T>::type;
        V checked{};
        if (parsed && SettingTraits<V, false>::Get(*parsed, checked)) {
            error = check_fn(checked);
            if (!error.empty()) parsed.reset();
        }
    }
    return parsed;
}

//! Check a stored JSON value of a setting of type T that was not parsed from
//! a string, like a value from the settings.json file. For a list setting
//! the value is one element.
template <typename T, auto check_fn>
bool SettingCheckStored(const SettingsValue& value, std::string& expected)
{
    if (value.isNull()) return true;
    using V = typename ValueType<T>::type;
    V converted{};
    if (!SettingTraits<V, false>::Get(value, converted)) {
        expected = strprintf("It must be %s.", SettingExpected<T>());
        return false;
    }
    if constexpr (!std::is_same_v<decltype(check_fn), std::nullptr_t>) {
        // A disabled setting is checked with the false, zero or empty value it
        // is retrieved as, so a check rejecting that value also rejects -nofoo.
        // A setting enabled without a value has no value to check.
        if (!value.isTrue()) expected = check_fn(converted);
    }
    return expected.empty();
}

//! Information ArgsManager needs about a setting of type T, including the
//! syntax it accepts, for ParseSettingValue().
template <typename T, SettingOptions options, auto check_fn>
ArgInfo SettingArgInfo()
{
    ArgInfo info{.legacy = options.legacy, .allow_disabled = options.allow_disabled, .allow_enabled = options.allow_enabled};
    // Whether the setting is a list is known from its type, unless it is
    // declared as unused.
    if constexpr (std::is_same_v<T, Unused>) {
        static_assert(options.legacy, "A setting declared with common::Unused has to be a legacy setting.");
    } else {
        info.list = ListSetting<T>;
    }
    if constexpr (!options.legacy) {
        using Traits = SettingTraits<T, false>;
        info.allow_disabled = info.allow_disabled && Traits::accept_disabled;
        info.allow_enabled = info.allow_enabled && Traits::accept_enabled;
        info.parse = &SettingParseValue<T, check_fn>;
        info.expected = &SettingExpected<T>;
        info.check_stored = &SettingCheckStored<T, check_fn>;
    }
    info.debug_only = options.debug_only;
    info.network_only = options.network_only;
    info.sensitive = options.sensitive;
    return info;
}

template <typename T, SettingOptions options, auto check_fn>
void SettingRegister(ArgsManager& manager, const std::string& summary, const std::string& help, OptionsCategory category)
{
    manager.AddArg(summary, help, category, SettingArgInfo<T, options, check_fn>());
}

//! Format a value the way it would be written on the command line, which is
//! how values set by code are stored.
template <typename T>
std::string SettingArgString(const T& value)
{
    if constexpr (std::same_as<T, bool>) {
        return value ? "1" : "0";
    } else if constexpr (std::integral<T>) {
        return util::ToString(value);
    } else if constexpr (std::same_as<T, fs::path>) {
        return fs::PathToString(value);
    } else {
        static_assert(std::same_as<T, std::string>, "Settings of this type can't be set by code.");
        return value;
    }
}

//! Retrieve value of a setting of type T.
template <typename T, SettingOptions options, auto check_fn = nullptr, typename DefaultFn = std::nullptr_t>
T SettingGet(const ArgsManager& manager, std::string_view summary, DefaultFn default_fn)
{
    // Raw JSON values are retrieved the same way for all settings.
    constexpr bool legacy{options.legacy || std::is_same_v<T, SettingsValue>};
    using Traits = SettingTraits<T, legacy>;
    const std::string name{SettingName(summary)};
    // Value to return if the setting was not specified, or was unset with
    // -foo=.
    auto unset_value{[&]() -> T {
        if constexpr (!std::is_same_v<DefaultFn, std::nullptr_t>) {
            return default_fn();
        } else if constexpr (legacy) {
            return T{};
        } else {
            static_assert(Traits::accept_unset, "Setting type has no value representing an unset setting, so the setting needs a default value, or a type like std::optional which has one.");
            return SettingUnset<T>();
        }
    }};
    // Values from the command line and configuration files were checked when
    // they were parsed, so this error can only happen for values that were
    // not parsed, like values in the settings.json file.
    auto invalid{[&](const SettingsValue& setting) {
        return std::runtime_error(strprintf("Invalid value %s for setting %s. It must be %s.", setting.write(), name, SettingExpected<T>()));
    }};
    // Call the setting's check function on a stored value. Values from the
    // command line and configuration files were already checked, so like
    // the error above this only happens for values that were not parsed.
    // Settings enabled without a value are not checked.
    auto check{[&](const SettingsValue& setting) {
        if constexpr (!legacy && !std::is_same_v<decltype(check_fn), std::nullptr_t>) {
            using V = typename ValueType<T>::type;
            V value{};
            if (setting.isNull() || setting.isTrue() || !SettingTraits<V, false>::Get(setting, value)) return;
            const std::string expected{check_fn(value)};
            if (!expected.empty()) throw std::runtime_error(strprintf("Invalid value %s for setting %s. %s", setting.write(), name, expected));
        }
    }};
    if constexpr (ListSetting<T>) {
        // If an empty value resets the list, values before it and values
        // from lower priority sources are not returned.
        const std::vector<SettingsValue> settings{manager.GetSettingsList(name, /*null_resets=*/!legacy && Traits::unset_resets)};
        if constexpr (legacy) {
            // Legacy: values are added to the default value instead of
            // replacing it, values that can't be converted are skipped, and
            // a disabled list is the default value instead of an empty list.
            T ret{unset_value()};
            for (const SettingsValue& setting : settings) Traits::Append(setting, ret);
            return ret;
        }
        // List values from all sources, after the last time the setting was
        // disabled.
        const bool negated{manager.GetSetting(name).isFalse()};
        if (settings.empty() && !negated) return unset_value();
        T ret{};
        if (negated) Traits::Disable(ret);
        for (const SettingsValue& setting : settings) {
            if (!Traits::Append(setting, ret)) throw invalid(setting);
            check(setting);
        }
        return ret;
    } else {
        const SettingsValue setting{manager.GetSetting(name)};
        if constexpr (legacy) {
            // Legacy: a value that can't be converted is ignored and the
            // default value is returned, and types like Unset are converted
            // from a null value.
            T ret{unset_value()};
            Traits::Get(setting, ret);
            return ret;
        }
        if (setting.isNull()) return unset_value();
        T ret{};
        if (!Traits::Get(setting, ret)) throw invalid(setting);
        check(setting);
        return ret;
    }
}

//! Whether a setting was specified, so it has a value to assign to an options
//! struct member. A setting that was unset with an empty value (-foo=) counts
//! as not specified.
template <typename T, SettingOptions options>
bool SettingSpecified(const ArgsManager& manager, const std::string& name)
{
    if constexpr (ListSetting<T>) {
        // A disabled list (-nofoo) is specified to be empty, except for
        // legacy settings, where it is the same as an unspecified list. A
        // list that was reset with an empty value is not specified.
        const bool null_resets{!options.legacy && SettingTraits<T, options.legacy>::unset_resets};
        return !manager.GetSettingsList(name, null_resets).empty() || (!options.legacy && manager.GetSetting(name).isFalse());
    }
    return !manager.GetSetting(name).isNull();
}

//! Default value function for retrieving a setting that is known to be
//! specified.
template <typename T>
struct NoUnsetValue {
    [[noreturn]] T operator()() const { throw std::logic_error("Specified setting has no value."); }
};

//! Assign the struct member a Field setting is bound to, if the setting was
//! specified.
template <typename F, SettingOptions options, auto check_fn, typename DefaultFn>
void SettingUpdate(const ArgsManager& manager, std::string_view summary, DefaultFn default_fn, typename FieldTraits<F>::struct_t& out)
{
    using Traits = FieldTraits<F>;
    using T = Traits::setting_t;
    if (!SettingSpecified<T, options>(manager, std::string{SettingName(summary)})) return;
    T value{[&]() -> T {
        if constexpr (options.legacy) {
            return SettingGet<T, options, check_fn>(manager, summary, default_fn);
        } else {
            // The setting was specified, so its unset value is not needed,
            // and the type does not need to have one.
            return SettingGet<T, options, check_fn>(manager, summary, NoUnsetValue<T>{});
        }
    }()};
    auto& member{out.*Traits::member};
    if constexpr (!std::is_same_v<decltype(Traits::convert), const std::nullptr_t>) {
        Traits::convert(member, value);
    } else if constexpr (std::is_assignable_v<typename Traits::member_t&, T>) {
        member = std::move(value);
    } else {
        // Setting type is a std::optional wrapping the member type.
        if (value) member = std::move(*value);
    }
}
} // namespace internal
} // namespace common

#endif // BITCOIN_COMMON_SETTING_INTERNAL_H
