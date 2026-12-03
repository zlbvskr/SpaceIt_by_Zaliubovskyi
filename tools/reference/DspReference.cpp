// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (c) 2026 Roman Zaliubovskyi

#include "DspReference.h"

#include <cmath>
#include <numbers>
#include <random>

namespace spaceit::reference
{
namespace
{
constexpr double pi = std::numbers::pi_v<double>;
}

std::complex<double> bandpassResponse(double frequencyHz, Bandpass band)
{
    const auto [centerHz, sampleRate, q] = band;
    if (frequencyHz <= 0.0 || frequencyHz >= sampleRate / 2.0)
        return {};

    const auto ratio = std::tan(pi * frequencyHz / sampleRate) / std::tan(pi * centerHz / sampleRate);
    const std::complex<double> s{0.0, ratio};
    return (s / q) / (s * s + s / q + 1.0);
}

FrozenBandpass::FrozenBandpass(Bandpass band)
{
    const auto [centerHz, sampleRate, q] = band;
    const auto g = std::tan(pi * centerHz / sampleRate);
    const auto damping = g / q;
    const auto denominator = 1.0 + damping + g * g;
    b0 = damping / denominator;
    a1 = 2.0 * (g * g - 1.0) / denominator;
    a2 = (1.0 - damping + g * g) / denominator;
}

double FrozenBandpass::process(double input) noexcept
{
    const auto output = b0 * (input - x2) - a1 * y1 - a2 * y2;
    x2 = x1;
    x1 = input;
    y2 = y1;
    y1 = output;
    return output;
}

std::complex<double> responseFromImpulse(std::span<const double> impulseResponse, double frequencyHz,
                                         double sampleRate)
{
    const auto rotation = std::polar(1.0, -2.0 * pi * frequencyHz / sampleRate);
    std::complex<double> phase{1.0, 0.0};
    std::complex<double> response{};
    for (const auto sample : impulseResponse)
    {
        response += sample * phase;
        phase *= rotation;
    }
    return response;
}

std::vector<double> silence(std::size_t count)
{
    return std::vector<double>(count, 0.0);
}

std::vector<double> impulse(std::size_t count)
{
    auto result = silence(count);
    if (!result.empty())
        result.front() = 1.0;
    return result;
}

std::vector<double> sine(SineSignal signal)
{
    const auto [count, sampleRate, frequencyHz, peak] = signal;
    std::vector<double> result(count);
    for (std::size_t i = 0; i < count; ++i)
        result[i] = peak * std::sin(2.0 * pi * frequencyHz * static_cast<double>(i) / sampleRate);
    return result;
}

std::vector<double> noise(NoiseSignal signal)
{
    const auto [count, peak, seed] = signal;
    std::mt19937 random(seed);
    std::vector<double> result(count);
    for (auto &sample : result)
        sample = peak * (2.0 * static_cast<double>(random()) / 4294967295.0 - 1.0);
    return result;
}

std::vector<double> kick(KickSignal signal)
{
    const auto [count, sampleRate] = signal;
    std::vector<double> result(count);
    for (std::size_t i = 0; i < count; ++i)
    {
        const auto t = static_cast<double>(i) / sampleRate;
        const auto phase = 55.0 * t - 65.0 * 0.012 * std::expm1(-t / 0.012);
        result[i] = 0.8 * std::exp(-t / 0.045) * std::sin(2.0 * pi * phase);
    }
    return result;
}

} // namespace spaceit::reference
