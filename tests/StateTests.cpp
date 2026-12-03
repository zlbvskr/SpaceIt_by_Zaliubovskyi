// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (c) 2026 Roman Zaliubovskyi

#include "RunTest.h"
#include "dsp/LatestValue.h"
#include "dsp/SessionState.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <limits>
#include <span>
#include <string_view>
#include <thread>
#include <vector>

namespace
{
using namespace spaceit::dsp;

template <std::size_t Length> constexpr auto fromHex(const char (&hex)[Length])
{
    static_assert((Length - 1) % 2 == 0);
    auto digit = [](const char c) { return c <= '9' ? c - '0' : c - 'a' + 10; };
    std::array<std::byte, (Length - 1) / 2> bytes{};
    for (std::size_t i = 0; i < bytes.size(); ++i)
        bytes[i] = static_cast<std::byte>(digit(hex[2 * i]) * 16 + digit(hex[2 * i + 1]));
    return bytes;
}

// The state callback in milestones 01–04 wrote no state bytes.
constexpr std::array<std::byte, 0> legacyState{};
// Archived schema 1 bytes, including four nonzero logical activity bands.
constexpr auto frozenState = fromHex("53544b5301000000"
                                     "0000000000c04240000000000088d340"
                                     "0000000000003440000000000000e03f"
                                     "0000000000c0824000000000000052c0"
                                     "000000000000324000000000000039c0"
                                     "050000000100000020000000"
                                     "000000000000d03f0000000000000000000000000000e03f0000000000000000"
                                     "0000000000000000000000000000000000000000000000000000000000000000"
                                     "000000000000000000000000000000000000000000000000000000000000e83f"
                                     "0000000000000000000000000000000000000000000000000000000000000000"
                                     "0000000000000000000000000000000000000000000000000000000000000000"
                                     "0000000000000000000000000000000000000000000000000000000000000000"
                                     "0000000000000000000000000000000000000000000000000000000000000000"
                                     "000000000000000000000000000000000000000000000000000000000000f03f");
constexpr std::size_t parameterBytes = 76;
constexpr std::size_t shapeStart = 84;
constexpr std::size_t slopeBytes = 2;

std::vector<std::byte> schema2Fixture(std::span<const std::byte> schema1, unsigned low = 1, unsigned high = 1)
{
    std::vector<std::byte> bytes(schema1.begin(), schema1.end());
    bytes[4] = std::byte{2};
    bytes.insert(bytes.begin() + parameterBytes, {static_cast<std::byte>(low), static_cast<std::byte>(high)});
    return bytes;
}
constexpr ParameterSnapshot savedParameters{.spacePercent = 37.5,
                                            .rangeLowHz = 20000.0,
                                            .rangeHighHz = 20.0,
                                            .attackMs = 0.5,
                                            .releaseMs = 600.0,
                                            .sensitivityDb = -72.0,
                                            .maxCutDb = 18.0,
                                            .focus = -25.0,
                                            .bypass = true,
                                            .selfKey = false,
                                            .midSide = true};
constexpr FrozenShape savedShape = [] {
    FrozenShape shape{.geometryVersion = 1};
    shape.activity[0] = 0.25;
    shape.activity[2] = 0.5;
    shape.activity[11] = 0.75;
    shape.activity[31] = 1.0;
    return shape;
}();

bool check(bool condition, std::string_view failure)
{
    if (!condition)
        std::cerr << failure << '\n';
    return condition;
}

struct ValueMutation
{
    std::size_t offset;
    double value;
};

void replaceDouble(std::span<std::byte> bytes, ValueMutation mutation)
{
    auto bits = std::bit_cast<std::uint64_t>(mutation.value);
    for (auto &byte : bytes.subspan(mutation.offset, 8))
    {
        byte = static_cast<std::byte>(bits & 0xff);
        bits >>= 8;
    }
}

bool stateMatches(std::span<const std::byte> bytes, const ParameterSnapshot &parameters,
                  const FrozenShape &shape)
{
    const auto state = decodeSessionState(bytes);
    return state && state->parameters == parameters && state->frozen == shape;
}

bool acceptsKnownSchema()
{
    const auto parameterRecord = std::span{frozenState}.first(parameterBytes);
    auto alternateFlags = frozenState;
    alternateFlags[72] = std::byte{2};
    auto selfKeyParameters = savedParameters;
    selfKeyParameters.bypass = false;
    selfKeyParameters.selfKey = true;
    selfKeyParameters.midSide = false;

    auto slopes = savedParameters;
    slopes.lowCutSlope = DetectionSlope::db48;
    slopes.highCutSlope = DetectionSlope::db12;
    return check(ParameterSnapshot{}.lowCutSlope == DetectionSlope::db24 &&
                     ParameterSnapshot{}.highCutSlope == DetectionSlope::db24,
                 "Default parameter snapshot must use 24 dB/oct slopes") &&
           check(stateMatches(legacyState, {}, {}), "Empty legacy state must restore 24 dB/oct defaults") &&
           check(stateMatches(frozenState, savedParameters, savedShape),
                 "Schema 1 fixture without slopes must load default 24 dB/oct") &&
           check(stateMatches(parameterRecord, savedParameters, {}),
                 "Schema 1 parameter-only state must load default 24 dB/oct") &&
           check(stateMatches(alternateFlags, selfKeyParameters, savedShape),
                 "Schema 1 choice flags must retain their wire ordering") &&
           check(std::ranges::equal(encodeSessionState({savedParameters, savedShape}),
                                    schema2Fixture(frozenState)),
                 "Save must emit schema 2 and both 24 dB/oct default slope choices") &&
           check(std::ranges::equal(encodeSessionState({savedParameters, {}}), schema2Fixture(parameterRecord)),
                 "Live state must omit the optional frozen shape") &&
           check(stateMatches(schema2Fixture(frozenState), savedParameters, savedShape),
                 "Schema 2 must restore 24 dB/oct defaults and the independent frozen fixture") &&
           check(stateMatches(schema2Fixture(frozenState, 2, 0), slopes, savedShape) &&
                     std::ranges::equal(encodeSessionState({slopes, savedShape}),
                                        schema2Fixture(frozenState, 2, 0)),
                 "Non-default slope choices and the frozen shape must round-trip") &&
           check(!decodeSessionState(schema2Fixture(parameterRecord, 3, 0)),
                 "Out-of-range low slope must reject the record") &&
           check(!decodeSessionState(schema2Fixture(parameterRecord, 0, 255)),
                 "Out-of-range high slope must reject the record") &&
           check(!decodeSessionState(std::span<const std::byte>{schema2Fixture(parameterRecord)}.first(
                     parameterBytes + slopeBytes - 1)),
                 "Truncated schema 2 slopes must reject the record");
}

bool rejectsInvalidBase()
{
    for (std::size_t size = 1; size < parameterBytes; ++size)
        if (!check(!decodeSessionState(std::span{frozenState}.first(size)),
                   "Truncated parameter record must be rejected"))
            return false;

    struct ByteMutation
    {
        std::size_t offset;
        std::byte value;
    };
    constexpr std::array byteMutations{ByteMutation{0, std::byte{0}}, ByteMutation{4, std::byte{0}},
                                       ByteMutation{4, std::byte{3}}, ByteMutation{72, std::byte{8}}};
    for (const auto &mutation : byteMutations)
    {
        auto corrupt = frozenState;
        corrupt[mutation.offset] = mutation.value;
        if (!check(!decodeSessionState(corrupt), "Bad magic, schema, or flags must be rejected"))
            return false;
    }

    constexpr std::array valueMutations{ValueMutation{8, 100.1},
                                        ValueMutation{16, 20001.0},
                                        ValueMutation{24, 19.0},
                                        ValueMutation{32, 0.49},
                                        ValueMutation{40, 600.1},
                                        ValueMutation{48, -11.0},
                                        ValueMutation{56, 0.99},
                                        ValueMutation{64, -101.0},
                                        ValueMutation{64, std::numeric_limits<double>::infinity()},
                                        ValueMutation{64, std::numeric_limits<double>::quiet_NaN()}};
    for (const auto &mutation : valueMutations)
    {
        auto corrupt = frozenState;
        replaceDouble(corrupt, mutation);
        if (!check(!decodeSessionState(corrupt), "Invalid parameter values must be rejected"))
            return false;
    }
    return true;
}

bool invalidFreezeRestoresLive()
{
    for (std::size_t size = parameterBytes + 1; size < frozenState.size(); ++size)
        if (!check(stateMatches(std::span{frozenState}.first(size), savedParameters, {}),
                   "Truncated frozen shape must restore live without losing parameters"))
            return false;

    std::array<std::byte, frozenState.size() + 1> oversized{};
    std::ranges::copy(frozenState, oversized.begin());
    if (!check(stateMatches(oversized, savedParameters, {}), "Extra shape bytes must restore live"))
        return false;

    auto corrupt = frozenState;
    corrupt[76] = std::byte{2};
    if (!check(stateMatches(corrupt, savedParameters, {}), "Unknown freeze geometry must restore live"))
        return false;
    corrupt = frozenState;
    corrupt[80] = std::byte{31};
    if (!check(stateMatches(corrupt, savedParameters, {}), "Wrong freeze band count must restore live"))
        return false;

    for (const auto activity :
         {-0.125, 1.125, std::numeric_limits<double>::infinity(), std::numeric_limits<double>::quiet_NaN()})
    {
        corrupt = frozenState;
        replaceDouble(corrupt, {.offset = shapeStart + std::size_t{8} * 13, .value = activity});
        if (!check(stateMatches(corrupt, savedParameters, {}), "Invalid activity must restore live"))
            return false;
    }

    corrupt = frozenState;
    for (std::size_t i = shapeStart; i < corrupt.size(); i += 8)
        replaceDouble(corrupt, {.offset = i, .value = 0.005});
    const auto parameterRecord = std::span{frozenState}.first(parameterBytes);
    FrozenShape belowCaptureThreshold{.geometryVersion = 1};
    belowCaptureThreshold.activity.fill(0.005);
    return check(stateMatches(corrupt, savedParameters, {}), "Inactive frozen shape must restore live") &&
           check(std::ranges::equal(encodeSessionState({savedParameters, belowCaptureThreshold}),
                                    schema2Fixture(parameterRecord)),
                 "Save must omit a shape below the capture threshold");
}

} // namespace

int main(int argc, char **argv)
{
    return spaceit::test::runTest([&] {
        const auto test = argc == 2 ? std::string_view{argv[1]} : std::string_view{};
        if (test == "schema")
            return acceptsKnownSchema() && rejectsInvalidBase() && invalidFreezeRestoresLive() ? 0 : 1;
        std::cerr << "Expected schema test case\n";
        return 2;
    });
}
