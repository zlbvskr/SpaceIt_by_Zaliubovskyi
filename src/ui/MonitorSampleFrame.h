// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (c) 2026 Roman Zaliubovskyi

#pragma once
#include <cstddef>
#include <cstdint>

namespace spaceit::ui
{
struct MonitorStreamFormat
{
    double sampleRate{};
    std::size_t mainChannels{};
};

struct MonitorStreamInfo
{
    std::uint64_t revision{};
    MonitorStreamFormat format;
};

struct MonitorSampleFrame
{
    static constexpr std::uint8_t flagHostBypassed = 1U << 0;
    static constexpr std::uint8_t flagInternalBypass = 1U << 1;
    static constexpr std::uint8_t flagAuditionHold = 1U << 2;
    static constexpr std::uint8_t flagDeltaActive = 1U << 3;
    static constexpr std::uint8_t flagKeyPresent = 1U << 4;
    static constexpr std::uint8_t flagKeyStereo = 1U << 5;

    float keyLeft{};
    float keyRight{};
    float dryLeft{};
    float dryRight{};
    float wetLeft{};
    float wetRight{};
    std::uint8_t flags{};
};
} // namespace spaceit::ui
