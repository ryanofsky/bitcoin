# Settings

This is an introduction for developers to declaring and using command line and
configuration file settings with the `common::Setting` class. The reference
documentation, with the details this guide leaves out, is in
[`src/common/setting.h`](../src/common/setting.h). Documentation for users of
settings is in [bitcoin-conf.md](bitcoin-conf.md).

## Status

New settings should be [checked settings](#checked-settings), whose values
are validated when they are parsed. Settings that existed before the
`Setting` class are [legacy settings](#legacy-settings), declared with
`SettingOptions{.legacy = true}`, and behave as they did.

## Declaring a setting

A setting is declared once, as a type alias in the `settings` namespace of a
`*_settings.h` header next to the code that uses it:

```cpp
namespace settings {
using RpcCookieFile = common::Setting<
    "-rpccookiefile=<loc>", fs::path, common::SettingOptions{.legacy = true},
    "Location of the auth cookie. Relative paths will be prefixed by a net-specific datadir location. (default: data dir)">
    ::Category<OptionsCategory::RPC>;
} // namespace settings
```

The template parameters are the name of the setting (optionally followed by
`=` and a description of its value for the help output), the C++ type it is
retrieved as, options like `debug_only`, `network_only` and `sensitive`, and
the help text. Other properties are added with accessors after the
declaration, most often:

| Accessor | Purpose |
|----------|---------|
| `::Category<OptionsCategory::RPC>` | Section of the help output the setting is listed in |
| `::Default<value>` | Default value, returned when the setting is not specified, and formatted into the `%` specifier of the help text |
| `::HelpArgs<args...>` | Constants to format into a help text with `%` specifiers |

## Using a setting

```cpp
settings::RpcCookieFile::Register(argsman);
...
fs::path cookie_file{settings::RpcCookieFile::Get(args)};
```

`Get()` returns the declared type, so a setting can't be retrieved as different
types in different places by accident, and a misspelled setting name is a
compile error. It returns the declared default if the setting was not
specified, or otherwise a default-constructed value.

Code can also set a setting, for example to change what one setting defaults
to when another one is specified. `SoftSet()` sets a value only if none was
specified, and `ForceSet()` overrides a value that was:

```cpp
if (settings::Listen::SoftSet(args, false)) {
    LogInfo("parameter interaction: -connect or -maxconnections=0 set -> setting -listen=0");
}
```

## Choosing a type

| Type | Use for |
|------|---------|
| `bool` | Settings that are on or off |
| integer types | Numbers |
| `std::string`, `fs::path` | Text and paths |
| `std::chrono` durations | Times, specified as an integer number of the duration's units |
| `std::optional<T>` | Settings without a simple default, or where code needs to know whether the setting was specified. It is `nullopt` if it was not |
| `std::vector<T>` | List settings, which can be specified more than once |
| `std::optional<std::vector<T>>` | Lists where not specifying the setting does not mean the same as an empty list, for example because the node then chooses automatically. It is `nullopt` if the setting was not specified, an empty list after `-nofoo`, and `-foo=` goes back to not specified |
| `std::variant<Enabled, T>` | Settings that do something when specified without a value, and can also be given one: `-foo` or `-foo=<value>`. A `-rescan` setting that takes an optional start height would be `std::variant<Enabled, int64_t>` |
| `std::vector<std::variant<Enabled, T>>` | Lists where each occurrence either names something or just turns the feature on, like `-blockfilterindex` and `-blockfilterindex=<type>` (whose list is also optional, so that `-blockfilterindex=` resets it) |
| `std::variant<Disabled, T>` | Settings where `-nofoo` is a state of its own, which code has to tell apart from an empty or zero value |
| `std::variant<Unset, ...>` | Settings without a default value where code has to know that nothing was specified, and the other alternatives have no value that can stand for it |
| other types | See [Custom types and checks](#custom-types-and-checks) |

The variant and list types are described [below](#lists-and-settings-with-more-than-one-form).

## Legacy settings

A setting declared with `SettingOptions{.legacy = true}` accepts any value on
the command line, and the value is converted to the declared type when it is
retrieved, the way the `ArgsManager` methods `GetArg()`, `GetIntArg()`,
`GetBoolArg()` and `GetArgs()` converted values before the `Setting` class
replaced them. For example `-foo=abc` is 0 if `-foo` is an
integer setting and false if it is a bool setting. Settings that existed
before the `Setting` class are legacy settings, so their behavior is
unchanged.

Code that used to retrieve one setting as different types can use the
`As<T>` accessor of a legacy setting, code that passed a default value when
retrieving a setting can pass it to `Get()`, and `Value()` returns the stored
JSON value. These mark places to clean up, and should not be used in new
code. The `As<T>` accessor and `Get()` with a default value are not available
for checked settings, which have one type and declare their default.

## Checked settings

A setting declared without the `legacy` option is a checked setting. Its
values are checked against its type when the command line and configuration
files are parsed, and a value that is not valid for the type is an error at
startup:

```
Error: Error parsing command line arguments: Cannot set -foo value to 'abc'. It must be set to an integer.
```

A setting can be specified in four ways, and its type determines which of
them it accepts:

| Term | Syntax | `bool` | integer | `std::string`, `fs::path` |
|------|--------|:------:|:-------:|:-------------------------:|
| Set to a value | `-foo=value` | `0` or `1` | an integer in range | anything |
| Enabled | `-foo` | true | error | error |
| Disabled | `-nofoo` | false | 0 | empty |
| Unset | `-foo=` | default | default | default |

An unset setting is retrieved as if it had not been specified. Because an
empty value is a way to specify that, `-foo=` on the command line goes back
to the default even if the configuration file has a value. Disabling can be
turned off for a setting with `SettingOptions{.allow_disabled = false}`.

Values in the `settings.json` file are checked when the file is read.

Removing `.legacy = true` from an existing declaration changes which values
the setting accepts, so it is a behavior change that needs a release note.

## Lists and settings with more than one form

A `std::vector<T>` setting is a list. Each value has to be valid for `T`, and
disabling the setting (`-nofoo`) clears the values specified before it. An
empty value (`-foo=`) is an element: an empty string, or `nullopt` in a
`std::vector<std::optional<T>>`.

With a plain list, code can't tell a setting that was not specified from one
that was disabled: both are empty lists. Use `std::optional<std::vector<T>>`
when they mean different things, like "connect automatically" and "make no
connections". It is `nullopt` when the setting was not specified, and an
empty value resets it to that, discarding values specified before it and
values from the configuration file.

A setting that can be specified in ways that mean different things is
declared with `std::variant`, using the marker types `common::Enabled`,
`common::Disabled` and `common::Unset` for the forms that have no value:

| Type | `-foo` | `-nofoo` | `-foo=abc` | not specified, or `-foo=` |
|------|--------|----------|------------|---------------------------|
| `std::variant<Enabled, std::string>` | `Enabled` | `""` | `"abc"` | default value, or `""` |
| `std::variant<Disabled, std::string>` | error | `Disabled` | `"abc"` | default value, or `""` |
| `std::variant<Unset, Enabled, Disabled, std::string>` | `Enabled` | `Disabled` | `"abc"` | default value, or `Unset` |

Each form is retrieved as the first alternative that accepts it, so the order
of alternatives matters: a marker type has to come before a type like
`std::string` that accepts the same form, and in
`std::variant<std::string, int64_t>` the integer is never used. `bool` is not
allowed as an alternative; use `Enabled` and `Disabled`.

Some advice on choosing:

- **`Enabled`** is for settings that read as a command, where the value is an
  optional detail. If the setting is only on or off, use `bool`.
- **Disabling a setting should mean none, false, zero or empty.** Nothing
  enforces this, and code can give `-nofoo` any meaning, but every basic type
  already retrieves it as false, 0 or empty, and settings are easier to use
  when `-nofoo` means the same thing everywhere. Add a `Disabled` alternative
  only when that value is also a legitimate value of the setting and code has
  to tell them apart, not to give `-nofoo` another meaning, even a plausible
  one like "no limit" for a maximum or limit: then `-nofoo` could mean either
  that the limit is 0 or that there is no limit. For such a setting, forbid
  disabling with `SettingOptions{.allow_disabled = false}`, and add an
  explicit value if "unlimited" is needed.
- **`Unset`** and defaults: a setting that is not specified is retrieved as
  its `::Default` value if it has one. Otherwise it is the first alternative
  that has a value for an unset setting: `Unset`, or an empty string or 0. So
  `Unset` is only ever retrieved from a setting without a default, and a
  variant in which no alternative has such a value, like
  `std::variant<Enabled, Disabled>`, does not compile without a default.
  Outside of variants, `std::optional<T>` does the same job.

## Custom types and checks

A type that is not a built-in setting type can be used as one by specializing
`common::SettingType`, saying which built-in type its values are specified as
and how they are converted:

```cpp
template <>
struct common::SettingType<OutputType> {
    using underlying = std::string;
    static std::string Expected() { return "one of " + FormatAllOutputTypes(); }
    static std::optional<OutputType> FromUnderlying(const std::string& value) { return ParseOutputType(value); }
};
```

A restriction that belongs to one setting, not to a type, is added with an
accessor. `Range`, `Min` and `Max` take the bounds of a number, and `Check`
takes a function returning what is expected if a value is not valid:

```cpp
    ::Range<1, MAX_CLUSTER_COUNT_LIMIT>
    ::Check<[](int64_t value) { return value % 2 ? "It must be even." : ""; }>
```

Both are applied when settings are parsed, so invalid values are errors at
startup like invalid values of built-in types. A check also applies to
`-nofoo`, which is 0 or empty, so a range that excludes 0 rejects it. Choose
an upper bound that catches mistakes, like a value with a few extra zeros,
not only one that keeps the number from overflowing: raising a limit later
is easy, but lowering one breaks configurations that used to work.

## Options structs

Code that keeps its options in a struct can declare settings from the
struct's members with `common::Field`, list them in a `common::SettingGroup`,
and fill the struct in one call:

```cpp
struct Options {
    bool enable_upnp{false};
    std::vector<fs::path> load_block;
};

using OptionsSettings = common::SettingGroup<
    common::Setting<"-upnp", common::Field<&Options::enable_upnp>, common::SettingOptions{},
        "Use UPnP to map the listening port (default: %u)">,
    common::Setting<"-loadblock=<file>", common::Field<&Options::load_block>, common::SettingOptions{},
        "Load blocks from a file on startup">>;

OptionsSettings::Register(argsman);
...
Options options;
OptionsSettings::Update(args, options);
```

`Update()` only assigns members whose settings were specified, so the member
initializers are the default values. A setting that is already declared can
be bound to a member with its `Field` accessor, and a member that is not
assigned directly from the setting value takes a function, as in
`settings::SignetChallenge::Field<&SigNetOptions::challenge, ParseSignetChallenge>`.
