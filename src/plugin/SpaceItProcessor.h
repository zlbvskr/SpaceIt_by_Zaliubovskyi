// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (c) 2026 Roman Zaliubovskyi

#pragma once

#include "MonitorStreamTap.h"
#include "ui/EditorModel.h"
#include "dsp/AnalysisTransport.h"
#include "dsp/LatestValue.h"
#include "dsp/SpaceItEngine.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <atomic>
#include <cstdint>
#include <mutex>

namespace spaceit::plugin
{
class SpaceItProcessor final : public juce::AudioProcessor, public ui::EditorModel
{
  public:
    SpaceItProcessor();

    const juce::String getName() const override;
    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    void reset() override;
    bool isBusesLayoutSupported(const BusesLayout &layouts) const override;

    void processBlock(juce::AudioBuffer<float> &, juce::MidiBuffer &) override;
    void processBlock(juce::AudioBuffer<double> &, juce::MidiBuffer &) override;
    void processBlockBypassed(juce::AudioBuffer<float> &, juce::MidiBuffer &) override;
    void processBlockBypassed(juce::AudioBuffer<double> &, juce::MidiBuffer &) override;
    juce::AudioProcessorParameter *getBypassParameter() const override;
    bool supportsDoublePrecisionProcessing() const override { return true; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    // The measured low-band fixtures stayed below -120 dBFS before this bound.
    double getTailLengthSeconds() const override { return 8.0; }

    bool hasEditor() const override { return true; }
    juce::AudioProcessorEditor *createEditor() override;

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String &) override {}
    void getStateInformation(juce::MemoryBlock &data) override;
    void setStateInformation(const void *, int) override;

    // Requests originate on the editor or host state thread.
    void requestFreeze(bool enabled) override;
    void requestMonitor(dsp::MonitorMode mode) override;
    [[nodiscard]] dsp::FreezeStatus getFreezeStatus() const noexcept override;
    [[nodiscard]] dsp::MonitorMode getMonitorMode() const noexcept override;
    [[nodiscard]] juce::AudioProcessorValueTreeState &parameterState() noexcept override { return parameters; }

    // The message-thread editor owns these operations.
    [[nodiscard]] std::uint64_t openAnalysis(bool includeMain) noexcept override
    {
        return analysis.open(includeMain);
    }
    void closeAnalysis(std::uint64_t generation) noexcept override { analysis.close(generation); }
    [[nodiscard]] bool readAnalysis(std::uint64_t generation, dsp::EditorAnalysisFrame &frame) noexcept override
    {
        return analysis.readLatest(generation, frame);
    }
    [[nodiscard]] std::uint64_t openMonitorStreams() noexcept override { return monitorStreams.open(); }
    void closeMonitorStreams(std::uint64_t generation) noexcept override { monitorStreams.close(generation); }
    [[nodiscard]] std::size_t readMonitorStreams(std::uint64_t generation,
                                                 std::span<MonitorSampleFrame> destination,
                                                 MonitorStreamInfo &info) noexcept override
    {
        return monitorStreams.read(generation, destination, info);
    }

  private:
    template <dsp::AudioSample Sample>
    void processAudio(juce::AudioBuffer<Sample> &buffer, bool hostBypassed) noexcept;
    [[nodiscard]] dsp::ParameterSnapshot loadParameters() const noexcept;
    void applyRestoredParameters(const dsp::ParameterSnapshot &values);
    void updateAudioControls() noexcept;
    void publishAudioState() noexcept;
    [[nodiscard]] std::uint8_t monitorFlags(bool hostBypassed, std::size_t keyChannels) const noexcept;

    struct FrozenRevision
    {
        std::uint64_t revision{};
        dsp::FrozenShape shape{};
    };

    juce::AudioProcessorValueTreeState parameters;
    struct RawParameters
    {
        const std::atomic<float> *space;
        const std::atomic<float> *source;
        const std::atomic<float> *rangeLow;
        const std::atomic<float> *rangeHigh;
        const std::atomic<float> *attack;
        const std::atomic<float> *release;
        const std::atomic<float> *threshold;
        const std::atomic<float> *ceiling;
        const std::atomic<float> *bypass;
        const std::atomic<float> *stereo;
        const std::atomic<float> *focus;
        const std::atomic<float> *lowCutSlope;
        const std::atomic<float> *highCutSlope;
    };
    const RawParameters raw;
    juce::AudioProcessorParameter *const bypassParameter;

    // Serialize the host/UI endpoints. The audio endpoints never acquire this mutex.
    std::mutex sessionMutex;
    dsp::FrozenShape savedFrozen;
    dsp::LatestValue<FrozenRevision> restoredToAudio;
    dsp::LatestValue<FrozenRevision> capturedToHost;
    std::atomic<std::uint64_t> restoreRevision{0};
    std::atomic<std::uint64_t> freezeRequest{0};
    std::atomic<std::uint64_t> monitorRequest{0};

    dsp::AnalysisTransport analysis;
    MonitorStreamTap monitorStreams;

    dsp::SpaceItEngine engine;
    dsp::ParameterSnapshot audioParameters;
    FrozenRevision pendingRestore;
    FrozenRevision lastPublished;
    std::uint64_t audioRevision{};
    std::uint64_t audioFreezeRequest{};
    std::uint64_t audioMonitorRequest{};
};
} // namespace spaceit::plugin
