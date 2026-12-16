// Copyright (c) 2024 The Bitcoin Core developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or http://www.opensource.org/licenses/mit-license.php.

#ifndef BITCOIN_COMMON_SETTING_H
#define BITCOIN_COMMON_SETTING_H

#include <common/args.h>

#include <univalue.h>

#include <algorithm>
#include <string>

namespace common {
//! State representing a setting that is unset
struct Unset {};
//! Type for declaring a setting that a program registers, so it is accepted,
//! and does not retrieve through the declaration. Examples are settings of
//! another program that are accepted and ignored. An unused setting has to
//! be a legacy setting, and it can't be retrieved with Setting::Get().
struct Unused {};
//! State representing a setting that is enabled without a value ("-setting")
struct Enabled {};
//! State representing a setting that is disabled ("-nosetting")
struct Disabled {};

//! Compile-time options controlling setting parsing behavior that can be passed
//! as a Setting<> struct template parameter below.
struct SettingOptions {
    //! Enable backwards compatible parsing and type-coercion behaviors. A
    //! legacy setting accepts any value, like a setting registered with
    //! ArgsManager::AddArg, and its value is coerced to the setting type when
    //! it is retrieved, so for example -foo=abc is 0 for an integer setting.
    //!
    //! Without this option the setting is a checked setting: its values are
    //! checked against the setting type when the command line and
    //! configuration files are parsed, and invalid values are errors. See
    //! the Setting documentation below for the syntax each type accepts.
    //!
    //! The option exists because checking values changes which values a
    //! setting accepts, so existing settings keep their behavior unless the
    //! option is removed from their declarations. New settings should not
    //! use it.
    bool legacy{false};
    //! Only list the setting in help output when debug help is requested.
    bool debug_only{false};
    //! Only use a value from the default section of a configuration file on
    //! mainnet, for settings that should not be shared between networks.
    bool network_only{false};
    //! The value is sensitive (such as a password) and should not be logged.
    bool sensitive{false};
    //! Whether the setting can be disabled (-nofoo).
    bool allow_disabled{true};
    //! Whether the setting can be enabled without a value (-foo).
    bool allow_enabled{true};
};

//! Enables passing string literals as single template arguments to other templates, nullable
template <size_t N, typename T = char[N]>
struct StringLiteral {
    constexpr StringLiteral(const char (&str)[N])
    {
        std::copy_n(str, N, value);
    }
    constexpr StringLiteral(std::nullptr_t)
    {
    }
    T value{};
};

StringLiteral(std::nullptr_t) -> StringLiteral<1, std::nullptr_t>;

template <auto member, auto convert, typename T>
struct Field;

//! Customization point for using a type as a setting type, by specializing
//! this struct. A custom type is specified with the syntax of another setting
//! type (the underlying type) and converted from it. Values that can't be
//! converted are rejected when the command line and configuration files are
//! parsed, like values that are invalid for built-in types. For example:
//!
//!     template <>
//!     struct common::SettingType<OutputType> {
//!         using underlying = std::string;
//!         static constexpr const char* expected{"legacy, p2sh-segwit, bech32 or bech32m"};
//!         static std::optional<OutputType> FromUnderlying(const std::string& value) { return ParseOutputType(value); }
//!         static std::string ToUnderlying(OutputType value) { return FormatOutputType(value); }
//!     };
//!
//! - underlying: setting type the values are specified as.
//! - expected: description of valid values completing the sentence "It must
//!   be ...", for error messages. A static Expected() function returning a
//!   std::string can be declared instead if the description is not a
//!   constant.
//! - FromUnderlying(): converts an underlying value, returning nullopt if it
//!   is not valid.
//! - ToUnderlying(): optional, converts a value back to the underlying type.
//!   It is used to show default values in help text.
//! - accept_disabled: optional bool, whether the setting can be disabled
//!   (-nofoo). By default a custom type can be disabled if its underlying
//!   type can, and the disabled setting has the value FromUnderlying()
//!   returns for the disabled value of the underlying type (0 or an empty
//!   string). If FromUnderlying() rejects that value, disabling the setting
//!   is an error. A setting where being disabled should be a state of its
//!   own can be declared with a type like std::variant<Disabled, T>.
//!
//! A type that means something more specific than the type it is stored in
//! should get a type of its own to specialize this for. For example a block
//! hash setting should use a block hash type, not uint256, because not every
//! setting that is a uint256 is a block hash.
template <typename T>
struct SettingType;
} // namespace common

#include <common/setting_internal.h>

namespace common {
//! Field type binding a setting to a member of an options struct, so the
//! member can be assigned from the setting with Setting::Update() or
//! SettingGroup::Update(). It is used in place of the setting type, either in
//! a setting declaration:
//!
//!     struct Options {
//!         bool enable_upnp{false};
//!         std::chrono::seconds bantime{24h};
//!     };
//!
//!     using Upnp = Setting<"-upnp", Field<&Options::enable_upnp>, {}, "Use UPnP (default: %u)">;
//!
//! or by binding a setting that was already declared with a type, using its
//! Field accessor:
//!
//!     using BanTime = settings::BanTime::Field<&Options::bantime, ParseBanTime>;
//!
//! @tparam member pointer to the struct member.
//!
//! @tparam convert optional function assigning the member from the setting
//!     value, for members which are not assigned directly from it. It is
//!     called as convert(member, value) when the struct is filled, and can
//!     throw an exception to reject the value, for example:
//!
//!     void ParseBanTime(std::chrono::seconds& out, const int64_t& value);
//!
//! @tparam T type of the setting, determining what syntax the setting
//!     accepts, as described in the Setting documentation below. By default
//!     this is the type of the convert function's second parameter, or the
//!     type of the member if there is no convert function.
//!
//! Update() only assigns the member if the setting was specified. Otherwise
//! the member is left alone, so the member initializer in the struct is the
//! default value and does not need to be repeated in the setting
//! declaration. The value of a default-constructed struct's member is also
//! used as the default value when the help string is formatted.
template <auto member, auto convert = nullptr, typename T = internal::FieldSettingType<member, convert>>
struct Field {
};

//! Setting template struct used to declare name, type, and behavior of command
//! line and configuration settings.
//!
//! The template takes 4 parameters meant to be specified by users, followed by
//! additional parameters that are used internally.
//!
//! @tparam summary string like "-fastprune" or "-blocksdir=<dir>" with the
//!     name of the setting and optional argument information
//!
//! @tparam T type of the setting. Accepts simple types like bool, int, and
//!     std::string, std::chrono durations, or composite types like
//!     std::optional<std::string> or std::vector<int>. The type common::Unused
//!     is for settings that are registered and not retrieved through the
//!     declaration. The type can also be a common::Field binding the setting to
//!     a member of an options struct, or any type common::SettingType is
//!     specialized for.
//!
//!     For checked settings (settings without the legacy option), the type
//!     determines which syntax is accepted on the command line and in
//!     configuration files, and what Get() returns:
//!
//!     | Syntax     | bool  | integer | std::string, fs::path |
//!     | ---------- | :---: | :-----: | :-------------------: |
//!     | -foo       | true  | error   | error                 |
//!     | -foo=1     | true  | 1       | "1"                   |
//!     | -foo=0     | false | 0       | "0"                   |
//!     | -foo=123   | error | 123     | "123"                 |
//!     | -foo=abc   | error | error   | "abc"                 |
//!     | -nofoo     | false | 0       | ""                    |
//!     | -nofoo=1   | false | 0       | ""                    |
//!     | -nofoo=abc | error | error   | error                 |
//!     | -foo=      | unset | unset   | unset                 |
//!
//!     Integer values have to be in the range of the integer type. A setting
//!     that is unset, because it was not specified or was specified with an
//!     empty value, is retrieved as its default value if it was declared
//!     with one, and otherwise as false, 0, or an empty string or path.
//!     An empty value overrides values specified earlier on the command line
//!     and values from configuration files, so it can be used to go back to
//!     the default.
//!
//!     Values that are not parsed from the command line or a configuration
//!     file, like values in the settings.json file and values set by code,
//!     have to be JSON values the type accepts: booleans, numbers and
//!     strings as shown above, or null for an unset setting. A string is
//!     also accepted by bool and integer settings if it would be valid on
//!     the command line. Values in settings.json are checked when the file
//!     is read, and other invalid values are errors when the setting is
//!     retrieved.
//!
//!     A checked setting can only be assigned once in a section of a
//!     configuration file.
//!
//!     std::optional<T> accepts the same syntax as T, and is retrieved as
//!     nullopt when the setting is unset. Use it when there is no simple
//!     default value, or when an unset setting needs to be distinguished
//!     from one that was specified.
//!
//!     std::vector<T> is a list setting which can be specified more than
//!     once. Each value has to be valid for T, -nofoo clears the values
//!     specified before it, and command line values are listed before
//!     configuration file values. std::optional<std::vector<T>> is nullopt
//!     when the setting is not specified and an empty list when it is
//!     disabled, for settings that need to tell these apart.
//!
//!     std::variant accepts what any of its alternative types accept, and
//!     can be used with the common::Enabled, common::Disabled and
//!     common::Unset types to give states of a setting their own values. For
//!     example std::variant<Enabled, std::string> is a setting that can be
//!     specified with or without a value (-foo or -foo=abc), and
//!     std::variant<Unset, Enabled, Disabled, std::string> also tells an
//!     unset setting and -nofoo apart from an empty string. Each kind of
//!     input is retrieved as the first alternative that accepts it. bool is
//!     not allowed as an alternative.
//!
//!     Whether a setting can be disabled is also determined by the type, and
//!     disabling can be disallowed with SettingOptions::allow_disabled.
//!
//! @tparam options SettingOptions instance specifying additional options to
//!        apply to this setting.
//!
//! @tparam help_str optional help string describing purpose and behavior of the
//!     setting. It can be a formatted string accepting printf-style % arguments,
//!     which can be formatted at runtime using HelpFn/HelpArgs or
//!     DefaultFn/DefaultArgs features (described below).
template <StringLiteral summary, typename T, SettingOptions options = SettingOptions{}, StringLiteral help_str = nullptr, auto help_fn = nullptr, auto default_fn = nullptr, OptionsCategory category = OptionsCategory::OPTIONS, auto check_fn = nullptr>
struct Setting {
    //! Type of the setting. Same as T unless T is a common::Field.
    using type = internal::FieldTraits<T>::setting_t;
    using value_t = internal::RemoveOptional<type>::type;

    //! Return help string describing setting.
    static std::string Help(const auto&... args)
    {
        return internal::SettingHelp<type, help_str>(help_fn, internal::HelpDefault<T>(default_fn), args...);
    }

    //! Return name of the setting, like "-foo".
    static std::string Name() { return std::string{internal::SettingName(summary.value)}; }

    //! Register setting with ArgsManager.
    static void Register(ArgsManager& manager, const auto&... args)
    {
        internal::SettingRegister<type, options, check_fn>(manager, summary.value, Help(args...), category);
    }

    //! Retrieve setting value from ArgsManager.
    static type Get(const ArgsManager& manager)
    {
        return internal::SettingGet<type, options, check_fn>(manager, summary.value, default_fn);
    }

    //! Assign the options struct member this setting is bound to, if the
    //! setting was specified. Only available if T is a common::Field.
    static void Update(const ArgsManager& manager, internal::FieldTraits<T>::struct_t& out)
    {
        internal::SettingUpdate<T, options, check_fn>(manager, summary.value, default_fn, out);
    }

    //! Retrieve setting value from ArgsManager, or the specified default value
    //! if the setting is unset. This is only available for legacy settings,
    //! where it replaces ArgsManager calls that passed a default value. A
    //! default value passed by the caller can differ from one call to the
    //! next, so a checked setting declares its default once, with Default or
    //! DefaultFn, or is declared as std::optional.
    static value_t Get(const ArgsManager& manager, const value_t& default_value)
        requires(options.legacy)
    {
        return internal::SettingGet<value_t, options, check_fn>(manager, summary.value, [&] { return default_value; });
    }

    //! Retrieve dynamically-typed settings value from ArgsManager. Can be used
    //! to access raw settings values for special cases, but this is primarily
    //! used by legacy code that preceded support for std::optional,
    //! common::Unset, and common::Disabled types and is used to check for
    //! values in disabled and unset states. New code should generally prefer to
    //! call Get() on a setting declared with a type that can represent these
    //! states, such as std::optional.
    static SettingsValue Value(const ArgsManager& manager)
    {
        return internal::SettingGet<SettingsValue, options>(manager, summary.value, nullptr);
    }

    //! Set the setting to a value if no value was specified for it, and
    //! return whether it was set. This is used to change the default value of
    //! one setting depending on the value of another one.
    static bool SoftSet(ArgsManager& manager, const value_t& value)
    {
        return manager.SoftSetArg(Name(), internal::SettingArgString(value));
    }

    //! Set the setting to a value, overriding values that were specified for
    //! it.
    static void ForceSet(ArgsManager& manager, const value_t& value)
    {
        manager.ForceSetArg(Name(), internal::SettingArgString(value));
    }

    //! HelpFn accessor specifying a lambda or callback function that can format the
    //! help string. The function should take the format string as an argument,
    //! plus any optional register_options passed to the Register method, and
    //! return a formatted std::string.
    template <auto _help_fn>
    using HelpFn = Setting<summary, T, options, help_str, _help_fn, default_fn, category, check_fn>;

    //! HelpArgs accessor which is a simpler alternative to HelpFn and can be
    //! used with the format string does not require any runtime values. It
    //! accept a list of constexpr values, and calls tinyformat to format the
    //! help string with those values.
    template <auto... args>
    using HelpArgs = HelpFn<internal::HelpFormat<args...>{}>;

    //! Default accessor which sets a default value for the Setting. The
    //! specified value will be returned by Setting::Get calls if the setting
    //! was not specified in the command line, config file, or settings.json
    //! file. The specified value will also be substituted in the help string if
    //! HelpArgs or HelpFn are not specified.
    template <auto _default>
    using Default = Setting<summary, T, options, help_str, help_fn, internal::Constant<_default>{}, category, check_fn>;

    //! DefaultFn accessor which sets a default value for the Setting. This
    //! provides the same functionality as the Default<> accessor described
    //! above, except it accepts a lambda expression instead of a constexpr
    //! value so the value does not have to be known at compile time.
    template <auto _default_fn>
    using DefaultFn = Setting<summary, T, options, help_str, help_fn, _default_fn, category, check_fn>;

    //! Category accessor overriding default setting OptionsCategory.
    template <OptionsCategory _category>
    using Category = Setting<summary, T, options, help_str, help_fn, default_fn, _category, check_fn>;

    //! Hidden accessor for registering the setting as a hidden setting, in
    //! OptionsCategory::HIDDEN and without help text. Hidden settings are
    //! not listed in help output, so the help text is dropped. This also means
    //! a program can register another program's setting as hidden without
    //! needing the functions and variables its help text is formatted with.
    using Hidden = Setting<summary, T, options, nullptr, nullptr, default_fn, OptionsCategory::HIDDEN, check_fn>;

    //! As accessor for retrieving the setting as a different type than the one
    //! it was declared with. It only exists to support legacy code that
    //! retrieves the same setting as different types in different places, and
    //! makes those places easy to find. The accessed setting has the same
    //! name and options as the declared one, so the two can't get out of
    //! sync, but it does not inherit the default value, which has the
    //! declared type. New code should use the declared type.
    //!
    //! It is a compile error to retrieve a checked setting with this accessor,
    //! because the values of a checked setting are only valid for the
    //! declared type.
    template <typename U>
    using As = Setting<summary, std::conditional_t<options.legacy, U, internal::AsAccessorRequiresLegacySetting>, options, help_str, help_fn, nullptr, category>;

    //! Field accessor binding the setting to a member of an options struct.
    //! See common::Field for the parameters. The setting type stays the same,
    //! so the convert function needs to accept it.
    template <auto member, auto convert = nullptr>
    using Field = Setting<summary, common::Field<member, convert, type>, options, help_str, help_fn, default_fn, category, check_fn>;

    //! Check accessor adding a check of values specified for the setting,
    //! for restrictions that are specific to the setting, like a minimum
    //! value. The function is called with each value when the command line
    //! and configuration files are parsed, and returns an empty string if
    //! the value is valid, or a sentence saying what is expected, which is
    //! added to the error message:
    //!
    //!     ::Check<[](int value) { return value < 1 ? "It must be at least 1." : ""; }>
    //!
    //! For list settings the function is called with each element. When a
    //! setting that is not a list is disabled, it is called with the false,
    //! zero or empty value the setting is retrieved as, so a check that
    //! rejects that value also rejects -nofoo. It is not called for a setting
    //! enabled without a value.
    //! Values that were not parsed, like values from the settings.json file,
    //! are checked when the setting is retrieved, and are an error then.
    //! Restrictions that apply to every setting of a type are better
    //! expressed as a type, see common::SettingType.
    //!
    //! A setting can have more than one check, including the ones the Range,
    //! Min and Max accessors add. They are applied in order, and the first
    //! error is reported.
    template <auto _check_fn>
    using Check = Setting<summary, T, options, help_str, help_fn, default_fn, category, internal::AddCheck<check_fn, _check_fn>()>;

    //! Range accessor adding a check that a numeric value is in [min, max],
    //! with an error like "It must be between 1 and 64.". For a std::chrono
    //! duration the bounds are counts of its units. Like any check, it also
    //! applies to -nofoo, which is 0, so a range that excludes 0 rejects it.
    //!
    //!     ::Range<1, MAX_CLUSTER_COUNT_LIMIT>
    template <auto min, auto max>
    using Range = Check<internal::RangeCheck<min, max>{}>;

    //! Min accessor, like Range with only a lower bound.
    template <auto min>
    using Min = Check<internal::RangeCheck<min, nullptr>{}>;

    //! Max accessor, like Range with only an upper bound.
    template <auto max>
    using Max = Check<internal::RangeCheck<nullptr, max>{}>;
};

//! List of settings bound to members of the same options struct with
//! common::Field, which can be registered and applied to the struct together:
//!
//!     using OptionsSettings = SettingGroup<Upnp, BanTime>;
//!
//!     OptionsSettings::Register(argsman);
//!     ...
//!     Options options;
//!     OptionsSettings::Update(argsman, options);
//!
//! A group can also contain other groups for the same struct.
template <typename... Settings>
struct SettingGroup {
    //! Register all settings in the group with ArgsManager.
    static void Register(ArgsManager& manager, const auto&... args)
    {
        (Settings::Register(manager, args...), ...);
    }

    //! Assign struct members from the settings that were specified.
    static void Update(const ArgsManager& manager, auto& out)
    {
        (Settings::Update(manager, out), ...);
    }
};
} // namespace common

#endif // BITCOIN_COMMON_SETTING_H
