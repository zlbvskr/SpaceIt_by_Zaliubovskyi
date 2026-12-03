// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (c) 2026 Roman Zaliubovskyi

#pragma once

#include "AnalysisFrame.h"
#include "KeyRange.h"

#include <array>
#include <cstddef>
#include <cstdint>

namespace spaceit::dsp
{
class Monitoring
{
  public:
    struct Channels
    {
        std::size_t main;
        std::size_t key;
    };

    struct Input
    {
        StereoSamples dry;
        StereoSamples wet;
        StereoSamples key;
    };

    // The engine validates the rate, channel counts and samples before calling this stage.
    void prepare(double sampleRate) noexcept;
    void reset() noexcept;
    void setRequestedMonitor(MonitorMode mode) noexcept;
    void updateControl(KeyRangeHz, std::size_t keyChannels) noexcept;
    void setPluginBypassed(bool bypassed) noexcept;
    [[nodiscard]] StereoSamples process(const Input &, Channels, bool forcedBypass) noexcept;
    void writeFrame(AnalysisFrame &frame, bool hostBypassed) const noexcept;
    [[nodiscard]] MonitorMode requestedMode() const noexcept { return requested; }

  private:
    struct SampleRamp
    {
        std::size_t remaining{};
        [[nodiscard]] double advance(std::size_t length, double step) noexcept;
    };

    struct MonitorWeights
    {
        double listen{};
        double delta{};
    };

    struct PreviewEdge
    {
        double coefficient{};
        double mix{};
    };

    struct PreviewRange
    {
        PreviewEdge highPass;
        PreviewEdge lowPass;
    };

    struct PreviewLane
    {
        double highPassMemory{};
        double lowPassMemory{};
    };

    struct LaneInput
    {
        double dry;
        double wet;
        double preview;
    };

    static bool applyEdge(double &input, double &memory, PreviewEdge edge, bool highPass) noexcept;
    static double selectMonitor(LaneInput, MonitorWeights) noexcept;
    void advanceMonitor(MonitorMode mode) noexcept;
    void advanceRange() noexcept;
    void updatePreview(StereoSamples key, Channels) noexcept;
    [[nodiscard]] double filterPreview(double input, PreviewLane &lane) noexcept;

    double sampleRate = 48000.0;
    std::size_t rampLength = 480;
    double rampStep = 1.0 / 480.0;

    bool pluginBypassed{};
    double wetGain = 1.0;
    double wetGainFrom = 1.0;
    SampleRamp bypassRamp;

    MonitorMode requested = MonitorMode::normal;
    MonitorMode targetMode = MonitorMode::normal;
    bool listenInvalidated{};
    MonitorWeights monitorFrom;
    MonitorWeights monitorWeights;
    SampleRamp monitorRamp;

    KeyRangeHz previousEdges;
    KeyRange previousRange = projectRange(previousEdges);
    PreviewRange rangeFrom;
    PreviewRange rangeTarget;
    PreviewRange range;
    SampleRamp rangeRamp;
    std::array<PreviewLane, 2> previewLanes{};
    StereoSamples lastPreview;
    std::size_t previewMainChannels{};
    std::size_t previewKeyChannels{};
    bool holdPreview{};
    std::uint32_t previewRecoveries{};
};
} // namespace spaceit::dsp
