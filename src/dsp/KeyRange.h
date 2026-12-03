// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (c) 2026 Roman Zaliubovskyi

#pragma once

#include <algorithm>
#include <cmath>

namespace spaceit::dsp
{
inline double smoothStep(double t) noexcept
{
    t = std::clamp(t, 0.0, 1.0);
    return t * t * (3.0 - 2.0 * t);
}

struct KeyRange
{
    double low;
    double high;
    double fade;
    bool openLow;
    bool openHigh;

    [[nodiscard]] double weight(double center) const noexcept
    {
        if (center < low || center > high)
            return 0.0;
        const auto lower = openLow ? 1.0 : smoothStep((center - low) / fade);
        const auto upper = openHigh ? 1.0 : smoothStep((high - center) / fade);
        return lower * upper;
    }
};

struct KeyRangeHz
{
    double low = 20.0;
    double high = 20000.0;
    bool operator==(const KeyRangeHz &) const = default;
};

inline KeyRange projectRange(KeyRangeHz edges) noexcept
{
    constexpr double minimumWidth = 1.0 / 16.0;
    constexpr double edgeWidth = 0.25;
    const double lowerBound = std::log2(20.0);
    const double upperBound = std::log2(20000.0);
    const auto rawLow = std::isfinite(edges.low) && edges.low > 0.0 ? std::log2(edges.low) : lowerBound;
    const auto rawHigh = std::isfinite(edges.high) && edges.high > 0.0 ? std::log2(edges.high) : upperBound;
    auto low = std::clamp(rawLow, lowerBound, upperBound);
    auto high = std::clamp(rawHigh, lowerBound, upperBound);
    if (high - low < minimumWidth)
    {
        // Project onto the minimum-width constraint in log frequency.
        low = std::clamp((rawLow + rawHigh) * 0.5 - minimumWidth * 0.5, lowerBound, upperBound - minimumWidth);
        high = std::min(low + minimumWidth, upperBound);
    }
    return {low, high, std::min(edgeWidth, (high - low) * 0.5), low == lowerBound, high == upperBound};
}
} // namespace spaceit::dsp
