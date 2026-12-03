// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (c) 2026 Roman Zaliubovskyi

#pragma once

#include "AnalysisFrame.h"
#include "OverlapFit.h"
#include "SvfBandpass.h"

namespace spaceit::dsp
{
class LinkedCutBank
{
  public:
    void prepare(double rate, const std::array<double, bandCount> &centers, std::size_t validBands,
                 OverlapMode mode) noexcept;
    void reset() noexcept;
    void trackChannels(std::size_t channels) noexcept;
    void updateTargets(AnalysisFrame &, const ParameterSnapshot &,
                       const std::array<double, bandCount> &activity, std::size_t elapsed) noexcept;
    [[nodiscard]] StereoSamples render(StereoSamples dry, double fraction) noexcept;
    void writeFrame(AnalysisFrame &) const noexcept;

  private:
    struct Band
    {
        SvfBandpass coefficients;
        double cutDb{};
        double previousTargetDb{};
        double rearmLowDb{};
        std::size_t holdRemaining{};
        bool holdArmed{};
    };

    struct Mix
    {
        double current{};
        double start{};
        double target{};
    };

    struct EnvelopeStep
    {
        std::size_t elapsed;
        double attackStep;
        double releasePerSample;
        double fullRelease;
    };

    struct Branch
    {
        std::array<std::array<SvfState, bandCount>, 2> states{};
        std::array<std::array<Mix, bandCount>, 2> mixes{};
        double focus{};
        bool midSide{};
    };

    enum class Lane : std::uint8_t
    {
        left,
        right
    };

    void updateBasis(const ParameterSnapshot &) noexcept;
    [[nodiscard]] std::size_t advanceHold(Band &, double target, const EnvelopeStep &) const noexcept;
    void advanceEnvelope(Band &, double target, const EnvelopeStep &) const noexcept;
    void setTargets(Branch &, std::size_t band, bool seed) noexcept;
    [[nodiscard]] StereoSamples renderBranch(Branch &, StereoSamples dry, double fraction) noexcept;
    [[nodiscard]] double renderLane(Branch &, double input, Lane) noexcept;

    std::array<Band, bandCount> bands{};
    std::array<Branch, 2> branches{};
    OverlapFit overlap;
    OverlapMode overlapMode = defaultOverlapMode;
    double sampleRate{};
    std::size_t activeBands{};
    std::size_t currentChannels{};
    std::size_t holdSamples{};
    std::size_t transitionSamples{};
    std::size_t transitionRemaining{};
    std::size_t primary{};
    double secondaryWeight{};
    bool basisInitialized{};
    std::uint32_t recoveries{};
};
} // namespace spaceit::dsp
