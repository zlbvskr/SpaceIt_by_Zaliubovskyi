// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (c) 2026 Roman Zaliubovskyi

#pragma once

#include <complex>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace spaceit::reference
{
// The oracle uses the prewarped analog response and the renderer uses a
// direct-form bilinear recurrence. Neither uses the runtime TPT state.
struct Bandpass
{
    double centerHz;
    double sampleRate;
    double q;
};

[[nodiscard]] std::complex<double> bandpassResponse(double frequencyHz, Bandpass);

class FrozenBandpass
{
  public:
    explicit FrozenBandpass(Bandpass);
    double process(double input) noexcept;

  private:
    double b0{}, a1{}, a2{};
    double x1{}, x2{}, y1{}, y2{};
};

[[nodiscard]] std::complex<double> responseFromImpulse(std::span<const double> impulseResponse,
                                                       double frequencyHz, double sampleRate);

[[nodiscard]] std::vector<double> silence(std::size_t count);
[[nodiscard]] std::vector<double> impulse(std::size_t count);

struct SineSignal
{
    std::size_t sampleCount;
    double sampleRate;
    double frequencyHz;
    double peak;
};

struct NoiseSignal
{
    std::size_t sampleCount;
    double peak;
    std::uint32_t seed;
};

struct KickSignal
{
    std::size_t sampleCount;
    double sampleRate;
};

[[nodiscard]] std::vector<double> sine(SineSignal);
[[nodiscard]] std::vector<double> noise(NoiseSignal);
[[nodiscard]] std::vector<double> kick(KickSignal);
} // namespace spaceit::reference
