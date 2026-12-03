// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (c) 2026 Roman Zaliubovskyi

#pragma once

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace spaceit::dsp
{
inline constexpr std::size_t bandCount = 32;
inline constexpr std::uint32_t freezeGeometryVersion = 1;
inline constexpr double minimumCaptureActivity = 0.01;

enum class DetectionSlope : std::uint8_t
{
    db12,
    db24,
    db48
};

struct ParameterSnapshot
{
    double spacePercent = 25.0;
    double rangeLowHz = 20.0;
    double rangeHighHz = 20000.0;
    double attackMs = 4.0;
    double releaseMs = 95.0;
    double sensitivityDb = -45.0;
    double maxCutDb = 12.0;
    double focus = 0.0;
    bool bypass = false;
    bool selfKey = false;
    bool midSide = false;
    DetectionSlope lowCutSlope = DetectionSlope::db24;
    DetectionSlope highCutSlope = DetectionSlope::db24;
    bool operator==(const ParameterSnapshot &) const = default;
};

enum class FreezeStatus : std::uint8_t
{
    live,
    pending,
    captured
};
enum class MonitorMode : std::uint8_t
{
    normal,
    listenSC,
    delta
};

struct FrozenShape
{
    std::uint32_t geometryVersion{};
    std::array<double, bandCount> activity{};
    bool operator==(const FrozenShape &) const = default;
};

[[nodiscard]] inline bool validFrozenShape(const FrozenShape &shape) noexcept
{
    if (shape.geometryVersion != freezeGeometryVersion)
        return false;
    bool meaningful = false;
    for (const auto activity : shape.activity)
    {
        if (!(activity >= 0.0 && activity <= 1.0))
            return false;
        meaningful |= activity >= minimumCaptureActivity;
    }
    return meaningful;
}

struct StereoSamples
{
    double left{};
    double right{};
};
} // namespace spaceit::dsp
