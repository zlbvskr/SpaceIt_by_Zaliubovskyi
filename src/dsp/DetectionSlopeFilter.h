// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (c) 2026 Roman Zaliubovskyi

#pragma once

#include "SessionTypes.h"
#include "SvfBandpass.h"

#if defined(__clang__)
#if __has_cpp_attribute(clang::nonblocking)
#define SPACEIT_DSP_NONBLOCKING [[clang::nonblocking]]
#endif
#endif
#ifndef SPACEIT_DSP_NONBLOCKING
#define SPACEIT_DSP_NONBLOCKING
#endif

namespace spaceit::dsp
{
// Starts dry. All three Butterworth orders stay warm while the edge is in use.
class DetectionEdge
{
  public:
    explicit DetectionEdge(bool highPass) noexcept : highPass(highPass) {}
    void prepare(double rate) noexcept;
    void configure(double cutoffHz, DetectionSlope slope, bool active) noexcept;
    void reset() noexcept;
    StereoSamples process(StereoSamples samples, std::size_t channels) noexcept SPACEIT_DSP_NONBLOCKING;

  private:
    static constexpr std::size_t sectionCount = 7;
    struct Section
    {
        double damping{};
        double a1{1.0};
        double a2{};
        double a3{};
        double process(double input, SvfState &state, bool highPass) const noexcept;
    };

    void updateCoefficients() noexcept;
    double renderLane(double input, std::array<SvfState, sectionCount> &lane) noexcept;

    bool highPass;
    bool started{};
    double sampleRate{48000.0};
    double cutoff{};
    double currentG{};
    double targetG{};
    double coefficientRatio{1.0};
    std::array<double, 4> currentMix{1.0, 0.0, 0.0, 0.0};
    std::array<double, 4> targetMix = currentMix;
    std::array<Section, sectionCount> sections{};
    std::array<std::array<SvfState, sectionCount>, 2> lanes{};
    std::size_t transitionLength{};
    std::size_t remaining{};
};

class DetectionSlopeFilter
{
  public:
    void prepare(double rate) noexcept;
    void reset() noexcept;
    void configure(const ParameterSnapshot &parameters) noexcept;
    StereoSamples process(StereoSamples samples, std::size_t channels, bool selfKey) noexcept;

  private:
    DetectionEdge low{true};
    DetectionEdge high{false};
    std::size_t keyChannels{};
    bool usingSelf{};
};
} // namespace spaceit::dsp
