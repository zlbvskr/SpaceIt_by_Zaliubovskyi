// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (c) 2026 Roman Zaliubovskyi

#pragma once

#include "dsp/AnalysisFrame.h"

#include <array>
#include <complex>

namespace spaceit::ui
{
class ResponsePlot
{
  public:
    static constexpr std::size_t pointCount = 320;
    static constexpr double lowFrequencyHz = 20.0;
    static constexpr double highFrequencyHz = 20000.0;
    static constexpr double scaleMaximumDb = 18.0;
    using Points = std::array<double, pointCount>;

    void prepare(double sampleRate) noexcept;
    [[nodiscard]] Points evaluate(const dsp::AnalysisFrame &) const noexcept;
    [[nodiscard]] const Points &frequencies() const noexcept { return plotFrequencies; }
    [[nodiscard]] const std::array<double, dsp::bandCount> &centers() const noexcept { return bandCenters; }
    [[nodiscard]] double rate() const noexcept { return sampleRate; }

  private:
    using Complex = std::complex<double>;
    using BandResponses = std::array<Complex, dsp::bandCount>;

    std::array<BandResponses, pointCount> responses{};
    std::array<double, dsp::bandCount> bandCenters{};
    Points plotFrequencies{};
    double sampleRate{};
    std::size_t supportedBands{};
};
} // namespace spaceit::ui
