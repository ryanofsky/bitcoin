// Copyright (c) 2025 The Bitcoin Core developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or http://www.opensource.org/licenses/mit-license.php.

#ifndef BITCOIN_TEST_UTIL_SETTING_TYPES_H
#define BITCOIN_TEST_UTIL_SETTING_TYPES_H

#include <common/setting.h>
#include <uint256.h>

#include <optional>
#include <string>

//! Types for tests of custom setting types. Types that common::SettingType is
//! specialized for have to be declared at namespace scope, outside of test
//! suites.
namespace example_types {
//! Block hash type. Not every setting that is a uint256 is a block hash, so
//! the setting type is a type of its own.
struct BlockHash {
    uint256 hash;
};

enum class Network { MAIN, TEST, REGTEST };

struct Percent {
    int value;
};
} // namespace example_types


// Types that are not built-in setting types can be used as setting types by
// saying which built-in type their values are specified as, and how they are
// converted. Values that can't be converted are rejected when settings are
// parsed.

template <>
struct common::SettingType<example_types::BlockHash> {
    using underlying = std::string;
    static constexpr const char* expected{"set to a block hash"};
    static std::optional<example_types::BlockHash> FromUnderlying(const std::string& value)
    {
        const auto hash{uint256::FromHex(value)};
        return hash ? std::optional{example_types::BlockHash{*hash}} : std::nullopt;
    }
};

template <>
struct common::SettingType<example_types::Network> {
    using underlying = std::string;
    static constexpr const char* expected{"main, test or regtest"};
    static std::optional<example_types::Network> FromUnderlying(const std::string& value)
    {
        if (value == "main") return example_types::Network::MAIN;
        if (value == "test") return example_types::Network::TEST;
        if (value == "regtest") return example_types::Network::REGTEST;
        return std::nullopt;
    }
    static std::string ToUnderlying(example_types::Network value)
    {
        return value == example_types::Network::MAIN ? "main" : value == example_types::Network::TEST ? "test" : "regtest";
    }
};

template <>
struct common::SettingType<example_types::Percent> {
    using underlying = int;
    static constexpr const char* expected{"set to a number from 0 to 100"};
    static std::optional<example_types::Percent> FromUnderlying(int value)
    {
        return value >= 0 && value <= 100 ? std::optional{example_types::Percent{value}} : std::nullopt;
    }
};

#endif // BITCOIN_TEST_UTIL_SETTING_TYPES_H
