// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (c) 2026 Roman Zaliubovskyi

#include "RunTest.h"
#include "plugin/SpaceItProcessor.h"
#include "dsp/SessionState.h"

#include <array>
#include <cmath>
#include <iostream>
#include <memory>
#include <numbers>
#include <optional>
#include <string_view>

namespace
{
namespace dsp = spaceit::dsp;
using spaceit::plugin::SpaceItProcessor;

bool prepare(SpaceItProcessor &processor)
{
    auto layout = processor.getBusesLayout();
    layout.inputBuses.set(1, juce::AudioChannelSet::mono());
    if (!processor.setBusesLayout(layout))
        return false;
    processor.prepareToPlay(48000.0, 64);
    return true;
}

juce::AudioBuffer<float> makeTone()
{
    constexpr int samples = 4096;
    juce::AudioBuffer<float> audio(3, samples);
    for (int sample = 0; sample < samples; ++sample)
    {
        const auto tone = static_cast<float>(std::sin(2 * std::numbers::pi * 883.469 * sample / 48000.0));
        audio.setSample(0, sample, 0.5f * tone);
        audio.setSample(1, sample, -0.25f * tone);
        audio.setSample(2, sample, 0.75f * tone);
    }
    return audio;
}

std::optional<dsp::SessionState> decode(const juce::MemoryBlock &chunk)
{
    return dsp::decodeSessionState({static_cast<const std::byte *>(chunk.getData()), chunk.getSize()});
}

bool capture(SpaceItProcessor &source, juce::MemoryBlock &chunk)
{
    if (!prepare(source))
        return false;
    auto *space = source.parameterState().getParameter("space");
    auto *slope = source.parameterState().getParameter("LOWCUT_SLOPE");
    space->setValueNotifyingHost(space->convertTo0to1(78.0f));
    slope->setValueNotifyingHost(1.0f);
    source.requestFreeze(true);
    source.requestMonitor(dsp::MonitorMode::delta);
    auto audio = makeTone();
    juce::MidiBuffer midi;
    source.processBlock(audio, midi);
    source.getStateInformation(chunk);
    const auto state = decode(chunk);
    return state && state->parameters.spacePercent == 78.0 &&
           state->parameters.lowCutSlope == dsp::DetectionSlope::db48 && dsp::validFrozenShape(state->frozen);
}

bool stateRoundTrip()
{
    SpaceItProcessor source;
    juce::MemoryBlock chunk;
    if (!capture(source, chunk))
        return false;

    SpaceItProcessor restored;
    restored.setStateInformation(chunk.getData(), static_cast<int>(chunk.getSize()));
    if (!prepare(restored))
        return false;
    auto audio = makeTone();
    audio.clear(2, 0, audio.getNumSamples());
    juce::MidiBuffer midi;
    restored.processBlock(audio, midi);
    if (restored.getFreezeStatus() != dsp::FreezeStatus::captured ||
        restored.getMonitorMode() != dsp::MonitorMode::normal)
        return false;

    const std::array invalid{std::byte{0x53}, std::byte{0x54}};
    restored.setStateInformation(invalid.data(), static_cast<int>(invalid.size()));
    juce::MemoryBlock savedAgain;
    restored.getStateInformation(savedAgain);
    return savedAgain == chunk;
}

bool editorOpenClose()
{
    SpaceItProcessor processor;
    if (!prepare(processor) || processor.getLatencySamples() != 0 || !processor.hasEditor() ||
        processor.acceptsMidi() || processor.producesMidi())
        return false;
    for (int iteration = 0; iteration < 3; ++iteration)
    {
        std::unique_ptr<juce::AudioProcessorEditor> editor(processor.createEditor());
        if (editor == nullptr || editor->getName() != "SpaceIt by Zaliubovskyi")
            return false;
        processor.requestMonitor(dsp::MonitorMode::delta);
        if (processor.getMonitorMode() != dsp::MonitorMode::delta)
            return false;
        editor.reset();
        if (processor.getMonitorMode() != dsp::MonitorMode::normal)
            return false;
    }
    return true;
}
} // namespace

int main(int argc, char **argv)
{
    return spaceit::test::runTest([&] {
        juce::ScopedJuceInitialiser_GUI juce;
        const std::string_view test = argc == 2 ? argv[1] : "";
        if ((test == "state" && stateRoundTrip()) || (test == "editor" && editorOpenClose()))
            return 0;
        std::cerr << "Failed processor check: " << test << '\n';
        return 1;
    });
}
