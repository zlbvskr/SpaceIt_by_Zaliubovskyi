// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (c) 2026 Roman Zaliubovskyi

#pragma once

#include "MonitorSampleFrame.h"
#include "dsp/EditorAnalysisFrame.h"

#include <cstddef>
#include <cstdint>
#include <span>

namespace juce
{
class AudioProcessorValueTreeState;
}

namespace spaceit::ui
{
class EditorModel
{
  public:
    virtual ~EditorModel() = default;

    virtual juce::AudioProcessorValueTreeState &parameterState() noexcept = 0;
    virtual void requestFreeze(bool enabled) = 0;
    virtual void requestMonitor(dsp::MonitorMode mode) = 0;
    [[nodiscard]] virtual dsp::FreezeStatus getFreezeStatus() const noexcept = 0;
    [[nodiscard]] virtual dsp::MonitorMode getMonitorMode() const noexcept = 0;
    [[nodiscard]] virtual std::uint64_t openAnalysis(bool includeMain) noexcept = 0;
    virtual void closeAnalysis(std::uint64_t generation) noexcept = 0;
    [[nodiscard]] virtual bool readAnalysis(std::uint64_t generation,
                                            dsp::EditorAnalysisFrame &frame) noexcept = 0;
    [[nodiscard]] virtual std::uint64_t openMonitorStreams() noexcept = 0;
    virtual void closeMonitorStreams(std::uint64_t generation) noexcept = 0;
    [[nodiscard]] virtual std::size_t readMonitorStreams(std::uint64_t generation,
                                                         std::span<MonitorSampleFrame>,
                                                         MonitorStreamInfo &) noexcept = 0;
};
} // namespace spaceit::ui
