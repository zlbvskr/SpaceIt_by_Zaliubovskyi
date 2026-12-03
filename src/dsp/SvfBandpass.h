// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (c) 2026 Roman Zaliubovskyi

#pragma once

#include <cmath>
#include <cstdint>
#include <limits>
#include <numbers>

namespace spaceit::dsp
{
inline constexpr double stateFloor = 1e-24;
inline constexpr double stateLimit = 1e8;

inline void countRecovery(std::uint32_t &count) noexcept
{
    if (count != std::numeric_limits<std::uint32_t>::max())
        ++count;
}

struct SvfState
{
    double ic1{};
    double ic2{};
};

struct SvfBandpass
{
    static constexpr double k = 1.0 / 4.3;
    double a1{};
    double a2{};
    double a3{};

    static SvfBandpass forCenter(double centerHz, double sampleRate) noexcept
    {
        const auto g = std::tan(std::numbers::pi_v<double> * centerHz / sampleRate);
        const auto a1 = 1.0 / (1.0 + g * (g + k));
        const auto a2 = g * a1;
        return {a1, a2, g * a2};
    }

    bool process(double input, SvfState &state, double &band) const noexcept
    {
        const auto v3 = input - state.ic2;
        const auto v1 = a1 * state.ic1 + a2 * v3;
        const auto v2 = state.ic2 + a2 * state.ic1 + a3 * v3;
        const auto next1 = 2.0 * v1 - state.ic1;
        const auto next2 = 2.0 * v2 - state.ic2;
        if (!(std::abs(next1) <= stateLimit && std::abs(next2) <= stateLimit))
        {
            state = {};
            band = 0.0;
            return false;
        }
        state.ic1 = std::abs(next1) < stateFloor ? 0.0 : next1;
        state.ic2 = std::abs(next2) < stateFloor ? 0.0 : next2;
        band = k * v1;
        return true;
    }
};
} // namespace spaceit::dsp
