// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (c) 2026 Roman Zaliubovskyi

#pragma once

#include "AnalysisTransport.h"
#include "BandDetector.h"
#include "DetectionSlopeFilter.h"
#include "FreezeControl.h"
#include "LinkedCutBank.h"
#include "Monitoring.h"

#include <concepts>
#include <cstddef>
#include <cstdint>
#include <span>

namespace spaceit::dsp
{
struct PrepareSpec
{
    double sampleRate{};
    std::size_t nominalBlockSize{};
    std::size_t mainChannels{};
    std::size_t keyChannels{};
    OverlapMode overlapMode = defaultOverlapMode;
};

template <typename Sample>
concept AudioSample = std::same_as<Sample, float> || std::same_as<Sample, double>;

template <AudioSample Sample> struct ProcessContext
{
    // Each plane holds sampleCount samples. Planes may share their start address
    // across inputs and outputs. Offset overlap and overlapping output planes are unsupported.
    std::span<const Sample *const> mainInput;
    std::span<Sample *const> mainOutput;
    std::span<const Sample *const> keyInput;
    std::size_t sampleCount{};
    bool hostBypassed{};
};

struct ParameterEvent
{
    std::size_t sampleOffset{};
    ParameterSnapshot values;
};

class SpaceItEngine
{
  public:
    [[nodiscard]] bool prepare(const PrepareSpec &spec) noexcept;
    void reset() noexcept;
    void release() noexcept;
    void requestFreeze(bool enabled) noexcept;
    void requestMonitor(MonitorMode mode) noexcept;
    void restoreFrozenShape(const FrozenShape &shape) noexcept;
    [[nodiscard]] const FrozenShape &frozenShape() const noexcept;
    [[nodiscard]] FreezeStatus freezeStatus() const noexcept;
    [[nodiscard]] MonitorMode requestedMonitor() const noexcept;

    // Zero-size or structurally invalid views leave the output and clock untouched.
    // Valid views before prepare render finite dry audio.
    template <AudioSample Sample>
    void process(const ProcessContext<Sample> &context, std::span<const ParameterEvent> events,
                 AnalysisTransport *editor = nullptr) noexcept SPACEIT_DSP_NONBLOCKING;

    [[nodiscard]] static constexpr int latencySamples() noexcept { return 0; }
    // Read from the audio owner, or while processing is stopped.
    [[nodiscard]] std::uint64_t samplePosition() const noexcept { return position; }
    [[nodiscard]] const AnalysisFrame &analysisFrame() const noexcept { return detector.analysisFrame(); }
    [[nodiscard]] const std::array<double, bandCount> &bandCentersHz() const noexcept
    {
        return detector.bandCentersHz();
    }

  private:
    struct SampleFrame
    {
        StereoSamples dry;
        StereoSamples key;
        std::size_t mainChannels;
        std::size_t keyChannels;
        bool validLeft;
        bool validRight;
        bool hostBypassed;
    };

    struct RenderedSample
    {
        StereoSamples audible;
        AnalysisFrame *tick;
    };

    AnalysisTransport::Request beginEditorBlock(AnalysisTransport *) noexcept SPACEIT_DSP_NONBLOCKING;
    void applyEventsAt(std::span<const ParameterEvent>, std::size_t &nextEvent,
                       std::size_t offset) noexcept SPACEIT_DSP_NONBLOCKING;
    AnalysisFrame *updateDetectorControl(std::size_t keyChannels) noexcept SPACEIT_DSP_NONBLOCKING;
    RenderedSample renderSample(const SampleFrame &, bool displayMainEnabled) noexcept SPACEIT_DSP_NONBLOCKING;
    template <AudioSample Sample>
    void processSample(const ProcessContext<Sample> &, std::size_t offset, AnalysisTransport *,
                       AnalysisTransport::Request &) noexcept SPACEIT_DSP_NONBLOCKING;
    void writeAnalysisTick(AnalysisFrame &, std::size_t channels, bool hostBypassed, AnalysisTransport *,
                           AnalysisTransport::Request &) noexcept SPACEIT_DSP_NONBLOCKING;

    DetectionSlopeFilter detectionSlope;
    BandDetector detector;
    BandDetector displayMain;
    LinkedCutBank cutBank;
    FreezeControl freeze;
    Monitoring monitor;
    ParameterSnapshot parameters;
    std::uint64_t position{};
    std::uint64_t editorGeneration{};
    std::uint64_t nextEditorSample{};
    std::size_t editorPeriod{};
    double sampleRate{};
    std::size_t controlPeriod{};
    std::size_t samplesUntilControl{};
    bool prepared{};
};
} // namespace spaceit::dsp
