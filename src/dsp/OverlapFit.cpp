// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (c) 2026 Roman Zaliubovskyi

#include "OverlapFit.h"
#include "SvfBandpass.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace spaceit::dsp
{
void OverlapFit::prepare(double sampleRate, const std::array<double, bandCount> &centers,
                         std::size_t validBands) noexcept
{
    count = std::min(validBands, centers.size());
    std::array<double, bandCount> warped{};
    for (std::size_t i = 0; i < count; ++i)
        warped[i] = std::tan(std::numbers::pi * centers[i] / sampleRate);

    constexpr double probeDb = 3.0;
    const auto relativePower = std::expm1(-probeDb * std::numbers::ln10 / 10.0);
    for (std::size_t i = 0; i < count; ++i)
    {
        const auto first = i < radius ? 0 : i - radius;
        const auto end = std::min(count, i + radius + 1);
        for (std::size_t j = first; j < end; ++j)
        {
            const auto ratio = warped[i] / warped[j];
            const auto loss = 1.0 - ratio * ratio;
            const auto damping = SvfBandpass::k * ratio;
            const auto w = damping * damping / (loss * loss + damping * damping);
            // One dB-normalized column per cut stage. The diagonal is solved implicitly.
            influence[i][j + radius - i] =
                i == j ? 0.0 : -10.0 * std::log1p(relativePower * w) / (std::numbers::ln10 * probeDb);
        }
    }
}

std::array<double, bandCount> OverlapFit::apply(const std::array<double, bandCount> &desired,
                                                double ceiling) const noexcept
{
    std::array<double, bandCount> estimates[2]{};
    for (std::size_t i = 0; i < count; ++i)
        estimates[0][i] = std::clamp(desired[i], 0.0, ceiling);

    constexpr std::size_t iterations = 4;
    for (std::size_t iteration = 0; iteration < iterations; ++iteration)
    {
        const auto &current = estimates[iteration % 2];
        auto &next = estimates[(iteration + 1) % 2];
        for (std::size_t i = 0; i < count; ++i)
        {
            if (desired[i] <= 0.0)
                continue;
            double overlap = 0.0;
            const auto first = i < radius ? 0 : i - radius;
            const auto end = std::min(count, i + radius + 1);
            for (std::size_t j = first; j < end; ++j)
                overlap += influence[i][j + radius - i] * current[j];
            next[i] = std::clamp(desired[i] - overlap, 0.0, ceiling);
        }
    }
    return estimates[iterations % 2];
}
} // namespace spaceit::dsp
