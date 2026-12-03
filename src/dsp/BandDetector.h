// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (c) 2026 Roman Zaliubovskyi

#pragma once

#include "AnalysisFrame.h"
#include "KeyRange.h"
#include "SvfBandpass.h"

namespace spaceit::dsp
{
class BandDetector
{
  public:
    // Called with a validated sample rate by the engine.
    void prepare(double sampleRate) noexcept;
    void reset() noexcept;
    void release() noexcept;
    struct Control
    {
        KeyRangeHz range;
        double thresholdDb;
    };

    void processSample(StereoSamples, std::size_t channels, bool selfKey) noexcept;
    AnalysisFrame &sampleFrame(std::uint64_t position, const Control &) noexcept;

    [[nodiscard]] const AnalysisFrame &analysisFrame() const noexcept { return frame; }
    [[nodiscard]] const std::array<double, bandCount> &bandCentersHz() const noexcept { return centersHz; }

  private:
    struct Band
    {
        SvfBandpass coefficients;
        std::array<SvfState, 2> lanes{};
        double power{};

        double process(double input, SvfState &lane, std::uint32_t &recoveries) const noexcept;
    };

    void clearHistory() noexcept;

    std::array<double, bandCount> centersHz{};
    std::array<double, bandCount> centersLog2Hz{};
    std::array<Band, bandCount> bands{};
    AnalysisFrame frame{};
    double risingCoefficient{};
    double fallingCoefficient{};
    std::size_t activeBands{};
    std::size_t keyChannels{};
    bool usingSelf{};
    std::uint32_t stateRecoveries{};
};
} // namespace spaceit::dsp
