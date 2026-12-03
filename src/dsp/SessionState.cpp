// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (c) 2026 Roman Zaliubovskyi

#include "SessionState.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cstdint>
#include <limits>

namespace spaceit::dsp
{
namespace
{
static_assert(std::numeric_limits<unsigned char>::digits == 8);
static_assert(std::numeric_limits<double>::is_iec559 && sizeof(double) == sizeof(std::uint64_t));

// State without trailing slope bytes initializes default 24 dB/oct edges from ParameterSnapshot.
// A stored capture then adds its geometry version, band count and activity.
constexpr std::array magic{std::byte{'S'}, std::byte{'T'}, std::byte{'K'}, std::byte{'S'}};
constexpr std::uint32_t schemaVersion = 2;
constexpr std::size_t slopeBytes = 2;
constexpr std::uint32_t bypassFlag = 1u << 0;
constexpr std::uint32_t selfKeyFlag = 1u << 1;
constexpr std::uint32_t midSideFlag = 1u << 2;
constexpr auto knownFlags = bypassFlag | selfKeyFlag | midSideFlag;

struct ParameterField
{
    double ParameterSnapshot::*member;
    double minimum;
    double maximum;
};

constexpr std::array parameterFields{ParameterField{&ParameterSnapshot::spacePercent, 0.0, 100.0},
                                     ParameterField{&ParameterSnapshot::rangeLowHz, 20.0, 20000.0},
                                     ParameterField{&ParameterSnapshot::rangeHighHz, 20.0, 20000.0},
                                     ParameterField{&ParameterSnapshot::attackMs, 0.5, 60.0},
                                     ParameterField{&ParameterSnapshot::releaseMs, 20.0, 600.0},
                                     ParameterField{&ParameterSnapshot::sensitivityDb, -72.0, -12.0},
                                     ParameterField{&ParameterSnapshot::maxCutDb, 1.0, 18.0},
                                     ParameterField{&ParameterSnapshot::focus, -100.0, 100.0}};
constexpr auto parameterBytes =
    magic.size() + 2 * sizeof(std::uint32_t) + parameterFields.size() * sizeof(std::uint64_t);
constexpr auto frozenBytes = 2 * sizeof(std::uint32_t) + bandCount * sizeof(std::uint64_t);

template <class UInt> void appendLittleEndian(std::vector<std::byte> &bytes, UInt value)
{
    for (std::size_t i = 0; i < sizeof(UInt); ++i)
    {
        bytes.push_back(static_cast<std::byte>(value & 0xffu));
        value >>= 8;
    }
}

template <class UInt> UInt readLittleEndian(std::span<const std::byte> &bytes) noexcept
{
    UInt value = 0;
    for (std::size_t i = 0; i < sizeof(UInt); ++i)
        value |= std::to_integer<UInt>(bytes[i]) << (8 * i);
    bytes = bytes.subspan(sizeof(UInt));
    return value;
}

bool readSlopes(std::span<const std::byte> &bytes, ParameterSnapshot &parameters) noexcept
{
    if (bytes.size() < slopeBytes)
        return false;
    constexpr auto maxSlope = static_cast<std::uint8_t>(DetectionSlope::db48);
    const auto low = std::to_integer<std::uint8_t>(bytes[0]);
    const auto high = std::to_integer<std::uint8_t>(bytes[1]);
    if (low > maxSlope || high > maxSlope)
        return false;
    parameters.lowCutSlope = static_cast<DetectionSlope>(low);
    parameters.highCutSlope = static_cast<DetectionSlope>(high);
    bytes = bytes.subspan(slopeBytes);
    return true;
}

FrozenShape readFrozenShape(std::span<const std::byte> bytes) noexcept
{
    if (bytes.size() != frozenBytes)
        return {};
    FrozenShape frozen;
    frozen.geometryVersion = readLittleEndian<std::uint32_t>(bytes);
    if (readLittleEndian<std::uint32_t>(bytes) != bandCount)
        return {};
    for (auto &activity : frozen.activity)
        activity = std::bit_cast<double>(readLittleEndian<std::uint64_t>(bytes));
    return validFrozenShape(frozen) ? frozen : FrozenShape{};
}
} // namespace

std::vector<std::byte> encodeSessionState(const SessionState &state)
{
    const auto captured = validFrozenShape(state.frozen);
    std::vector<std::byte> bytes;
    bytes.reserve(parameterBytes + slopeBytes + (captured ? frozenBytes : 0));
    bytes.insert(bytes.end(), magic.begin(), magic.end());
    appendLittleEndian(bytes, schemaVersion);
    for (const auto &field : parameterFields)
        appendLittleEndian(bytes, std::bit_cast<std::uint64_t>(state.parameters.*field.member));

    const auto flags = (state.parameters.bypass ? bypassFlag : 0u) |
                       (state.parameters.selfKey ? selfKeyFlag : 0u) |
                       (state.parameters.midSide ? midSideFlag : 0u);
    appendLittleEndian(bytes, flags);
    bytes.push_back(static_cast<std::byte>(state.parameters.lowCutSlope));
    bytes.push_back(static_cast<std::byte>(state.parameters.highCutSlope));

    if (captured)
    {
        appendLittleEndian(bytes, state.frozen.geometryVersion);
        appendLittleEndian(bytes, static_cast<std::uint32_t>(bandCount));
        for (const auto activity : state.frozen.activity)
            appendLittleEndian(bytes, std::bit_cast<std::uint64_t>(activity));
    }
    return bytes;
}

std::optional<SessionState> decodeSessionState(std::span<const std::byte> bytes) noexcept
{
    // Milestones 01–04 wrote an empty state and had no stored parameters.
    if (bytes.empty())
        return SessionState{};
    if (bytes.size() < parameterBytes || !std::ranges::equal(bytes.first(magic.size()), magic))
        return std::nullopt;
    bytes = bytes.subspan(magic.size());
    const auto version = readLittleEndian<std::uint32_t>(bytes);
    if (version != 1 && version != schemaVersion)
        return std::nullopt;

    SessionState state;
    for (const auto &field : parameterFields)
    {
        const auto value = std::bit_cast<double>(readLittleEndian<std::uint64_t>(bytes));
        if (!(value >= field.minimum && value <= field.maximum))
            return std::nullopt;
        state.parameters.*field.member = value;
    }

    const auto flags = readLittleEndian<std::uint32_t>(bytes);
    if ((flags & ~knownFlags) != 0)
        return std::nullopt;
    state.parameters.bypass = (flags & bypassFlag) != 0;
    state.parameters.selfKey = (flags & selfKeyFlag) != 0;
    state.parameters.midSide = (flags & midSideFlag) != 0;
    if (version == schemaVersion && !readSlopes(bytes, state.parameters))
        return std::nullopt;
    state.frozen = readFrozenShape(bytes);
    return state;
}
} // namespace spaceit::dsp
