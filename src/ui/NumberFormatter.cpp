// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (c) 2026 Roman Zaliubovskyi

#include "NumberFormatter.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstdio>

namespace spaceit::ui
{
namespace
{
double sanitize(double value) noexcept
{
    return std::isfinite(value) ? value : 0.0;
}

std::string formatFixed2(double value)
{
    auto clean = sanitize(value);
    if (std::abs(clean) < 0.005)
        clean = 0.0;
    std::array<char, 64> buffer{};
    const auto [ptr, ec] =
        std::to_chars(buffer.data(), buffer.data() + buffer.size(), clean, std::chars_format::fixed, 2);
    if (ec == std::errc{})
        return std::string(buffer.data(), ptr);
    return "0.00";
}

std::string formatInteger(long long value)
{
    std::array<char, 32> buffer{};
    const auto [ptr, ec] = std::to_chars(buffer.data(), buffer.data() + buffer.size(), value);
    if (ec == std::errc{})
        return std::string(buffer.data(), ptr);
    return "0";
}
} // namespace

std::string NumberFormatter::formatPercent(double value)
{
    return formatFixed2(value) + " %";
}

std::string NumberFormatter::formatDb(double value)
{
    return formatFixed2(value) + " dB";
}

std::string NumberFormatter::formatDbfs(double value)
{
    return formatFixed2(value) + " dBFS";
}

std::string NumberFormatter::formatTimeMs(double ms)
{
    const auto safe = std::max(0.0, sanitize(ms));
    if (safe >= 999.995)
        return formatFixed2(safe / 1000.0) + " s";
    return formatFixed2(safe) + " ms";
}

std::string NumberFormatter::formatFrequencyHz(double hz)
{
    const auto safe = std::max(0.0, sanitize(hz));
    const auto roundedHz = std::llround(safe);
    if (roundedHz >= 1000)
        return formatFixed2(safe / 1000.0) + " kHz";
    return formatInteger(roundedHz) + " Hz";
}

std::string NumberFormatter::formatPlain(double value)
{
    return formatFixed2(value);
}

std::string NumberFormatter::formatParameter(std::string_view parameterId, double value)
{
    if (parameterId == "space")
        return formatPercent(value);
    if (parameterId == "rangeLowHz" || parameterId == "rangeHighHz")
        return formatFrequencyHz(value);
    if (parameterId == "attackMs" || parameterId == "releaseMs")
        return formatTimeMs(value);
    if (parameterId == "sensitivityDb")
        return formatDbfs(value);
    if (parameterId == "maxCutDb")
        return formatDb(value);
    if (parameterId == "focus")
        return formatPlain(value);
    if (parameterId == "keySource")
        return sanitize(value) >= 0.5 ? "SELF" : "EXTERNAL";
    if (parameterId == "stereoMode")
        return sanitize(value) >= 0.5 ? "M/S" : "L/R";
    if (parameterId == "bypass")
        return sanitize(value) >= 0.5 ? "ON" : "OFF";
    if (parameterId == "LOWCUT_SLOPE" || parameterId == "HIGHCUT_SLOPE")
    {
        const auto index = std::clamp(static_cast<int>(std::llround(sanitize(value))), 0, 2);
        constexpr std::array labels{"12 dB/oct", "24 dB/oct", "48 dB/oct"};
        return labels[static_cast<std::size_t>(index)];
    }
    return formatPlain(value);
}
} // namespace spaceit::ui
