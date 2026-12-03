// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (c) 2026 Roman Zaliubovskyi

#include "SpaceItProcessor.h"
#include "ui/SpaceItEditor.h"
#include <algorithm>
#include <array>

namespace spaceit::plugin
{
namespace
{
bool isMonoOrStereo(const juce::AudioChannelSet &layout)
{
    return layout == juce::AudioChannelSet::mono() || layout == juce::AudioChannelSet::stereo();
}

} // namespace

const juce::String SpaceItProcessor::getName() const
{
    return JucePlugin_Name;
}

juce::AudioProcessorParameter *SpaceItProcessor::getBypassParameter() const
{
    return bypassParameter;
}

bool SpaceItProcessor::isBusesLayoutSupported(const BusesLayout &layouts) const
{
    if (layouts.inputBuses.size() != 2 || layouts.outputBuses.size() != 1)
        return false;

    const auto &main = layouts.getMainInputChannelSet();
    const auto &key = layouts.getChannelSet(true, 1);
    return isMonoOrStereo(main) && main == layouts.getMainOutputChannelSet() &&
           (key.isDisabled() || isMonoOrStereo(key));
}

void SpaceItProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    monitorStreams.configure({});
    // A failed prepare leaves the baseline in safe dry mode.
    if (engine.prepare({sampleRate, static_cast<std::size_t>(std::max(samplesPerBlock, 0)),
                        static_cast<std::size_t>(getMainBusNumInputChannels()),
                        static_cast<std::size_t>(getChannelCountOfBus(true, 1))}))
    {
        monitorStreams.configure(
            {.sampleRate = sampleRate, .mainChannels = static_cast<std::size_t>(getMainBusNumInputChannels())});
        updateAudioControls();
        publishAudioState();
    }
}

void SpaceItProcessor::releaseResources()
{
    monitorStreams.configure({});
    engine.release();
}

void SpaceItProcessor::reset()
{
    monitorStreams.reset();
    engine.reset();
}

template <dsp::AudioSample Sample>
void SpaceItProcessor::processAudio(juce::AudioBuffer<Sample> &buffer, bool hostBypassed) noexcept
{
    const auto samples = buffer.getNumSamples();
    const auto mainChannels = getMainBusNumInputChannels();
    const auto keyChannels = getChannelCountOfBus(true, 1);
    if (samples == 0 || mainChannels < 1 || mainChannels > 2 || getMainBusNumOutputChannels() != mainChannels ||
        keyChannels < 0 || keyChannels > 2 || buffer.getNumChannels() < mainChannels + keyChannels)
        return;

    juce::ScopedNoDenormals noDenormals;
    const auto mainIn = getBusBuffer(buffer, true, 0);
    auto mainOut = getBusBuffer(buffer, false, 0);
    const auto sidechain = keyChannels == 0 ? juce::AudioBuffer<Sample>{} : getBusBuffer(buffer, true, 1);
    const dsp::ProcessContext<Sample> context{
        .mainInput = {mainIn.getArrayOfReadPointers(), static_cast<std::size_t>(mainChannels)},
        .mainOutput = {mainOut.getArrayOfWritePointers(), static_cast<std::size_t>(mainChannels)},
        .keyInput = {sidechain.getArrayOfReadPointers(), static_cast<std::size_t>(keyChannels)},
        .sampleCount = static_cast<std::size_t>(samples),
        .hostBypassed = hostBypassed};
    const auto monitorGeneration = monitorStreams.currentGeneration();
    const auto firstSample = engine.samplePosition();
    updateAudioControls();
    const auto tapKey = audioParameters.selfKey ? context.mainInput : context.keyInput;
    std::size_t monitorSrcOffset = 0;
    if (monitorGeneration != 0)
        monitorSrcOffset = monitorStreams.writePreProcess<Sample>(
            monitorGeneration, {.dry = context.mainInput, .key = tapKey, .sampleCount = context.sampleCount});
    const std::array events{dsp::ParameterEvent{0, audioParameters}};
    engine.process(context, events, &analysis);
    if (monitorGeneration != 0 && engine.samplePosition() != firstSample)
        monitorStreams.commitPostProcess<Sample>(
            monitorGeneration, {mainOut.getArrayOfReadPointers(), context.mainOutput.size()},
            {.sourceOffset = monitorSrcOffset, .flags = monitorFlags(hostBypassed, tapKey.size())});
    publishAudioState();
}

std::uint8_t SpaceItProcessor::monitorFlags(bool hostBypassed, std::size_t keyChannels) const noexcept
{
    const auto &frame = engine.analysisFrame();
    const auto mode = engine.requestedMonitor();
    std::uint8_t flags = 0;
    if (hostBypassed)
        flags |= MonitorStreamTap::flagHostBypassed;
    if (audioParameters.bypass)
        flags |= MonitorStreamTap::flagInternalBypass;
    if (mode == dsp::MonitorMode::listenSC || frame.listenWeight > 0.0)
        flags |= MonitorStreamTap::flagAuditionHold;
    if (!hostBypassed && !audioParameters.bypass && frame.listenWeight == 0.0 &&
        mode == dsp::MonitorMode::delta)
        flags |= MonitorStreamTap::flagDeltaActive;
    if (keyChannels > 0)
        flags |= MonitorStreamTap::flagKeyPresent;
    if (keyChannels >= 2)
        flags |= MonitorStreamTap::flagKeyStereo;
    return flags;
}

void SpaceItProcessor::processBlock(juce::AudioBuffer<float> &buffer, juce::MidiBuffer &)
{
    processAudio(buffer, false);
}

void SpaceItProcessor::processBlock(juce::AudioBuffer<double> &buffer, juce::MidiBuffer &)
{
    processAudio(buffer, false);
}

void SpaceItProcessor::processBlockBypassed(juce::AudioBuffer<float> &buffer, juce::MidiBuffer &)
{
    processAudio(buffer, true);
}

void SpaceItProcessor::processBlockBypassed(juce::AudioBuffer<double> &buffer, juce::MidiBuffer &)
{
    processAudio(buffer, true);
}

juce::AudioProcessorEditor *SpaceItProcessor::createEditor()
{
    return new ui::SpaceItEditor(*this, *this);
}
} // namespace spaceit::plugin

juce::AudioProcessor *JUCE_CALLTYPE createPluginFilter()
{
    return new spaceit::plugin::SpaceItProcessor();
}
