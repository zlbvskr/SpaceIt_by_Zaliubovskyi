// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (c) 2026 Roman Zaliubovskyi

#include "RunTest.h"
#include "plugin/SpaceItProcessor.h"
#include "ui/SpaceItEditor.h"

#include <array>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <numbers>
#include <stdexcept>
#include <string_view>

namespace
{
using spaceit::plugin::SpaceItProcessor;
using spaceit::ui::SpaceItEditor;

void require(bool condition, const char *message)
{
    if (!condition)
        throw std::runtime_error(message);
}

struct Parameter
{
    const char *id;
    float minimum;
    float maximum;
    float initial;
};

constexpr std::array expected{
    Parameter{"space", 0, 100, 25},
    Parameter{"keySource", 0, 1, 0},
    Parameter{"rangeLowHz", 20, 20000, 20},
    Parameter{"rangeHighHz", 20, 20000, 20000},
    Parameter{"attackMs", 0.5f, 60, 4},
    Parameter{"releaseMs", 20, 600, 95},
    Parameter{"sensitivityDb", -72, -12, -45},
    Parameter{"maxCutDb", 1, 18, 12},
    Parameter{"bypass", 0, 1, 0},
    Parameter{"stereoMode", 0, 1, 0},
    Parameter{"focus", -100, 100, 0},
    Parameter{"LOWCUT_SLOPE", 0, 2, 1},
    Parameter{"HIGHCUT_SLOPE", 0, 2, 1},
};

void verifyParameters()
{
    SpaceItProcessor processor;
    require(processor.getParameters().size() == static_cast<int>(expected.size()), "parameter count");
    for (std::size_t index = 0; index < expected.size(); ++index)
    {
        const auto &contract = expected[index];
        const auto *parameter = processor.parameterState().getParameter(contract.id);
        require(parameter == processor.getParameters()[static_cast<int>(index)], contract.id);
        require(parameter != nullptr && parameter->getVersionHint() == 1, contract.id);
        const auto &range = parameter->getNormalisableRange();
        require(range.start == contract.minimum && range.end == contract.maximum, contract.id);
        require(std::abs(parameter->convertFrom0to1(parameter->getDefaultValue()) - contract.initial) <=
                    0.0001f,
                contract.id);
    }
}

void setParameter(SpaceItProcessor &processor, const char *id, float value)
{
    auto *parameter = processor.parameterState().getParameter(id);
    require(parameter != nullptr, id);
    parameter->setValueNotifyingHost(parameter->convertTo0to1(value));
}

void enableKey(SpaceItProcessor &processor)
{
    auto layout = processor.getBusesLayout();
    layout.inputBuses.set(1, juce::AudioChannelSet::mono());
    require(processor.setBusesLayout(layout), "mono key layout");
    processor.prepareToPlay(48000.0, 64);
}

void fillBlock(juce::AudioBuffer<double> &block, int start, bool keyActive)
{
    for (int sample = 0; sample < block.getNumSamples(); ++sample)
    {
        const auto t = static_cast<double>(start + sample) * 2.0 * std::numbers::pi / 48000.0;
        const auto low = std::sin(t * 55.0);
        const auto mid = std::sin(t * 877.0);
        const auto high = std::sin(t * 5801.0);
        block.setSample(0, sample, 0.22 * low + 0.15 * mid + 0.09 * high);
        block.setSample(1, sample, 0.16 * low - 0.12 * mid + 0.12 * high);
        block.setSample(2, sample, keyActive ? 0.4 * low + 0.2 * mid : 0.0);
    }
}

void renderAudio(const std::filesystem::path &destination)
{
    SpaceItProcessor processor;
    enableKey(processor);
    setParameter(processor, "space", 80.0f);
    juce::AudioBuffer<double> block(3, 64);
    juce::MidiBuffer midi;
    std::ofstream stream(destination, std::ios::binary);
    for (int start = 0; start < 12288; start += block.getNumSamples())
    {
        if (start == 4096)
            setParameter(processor, "LOWCUT_SLOPE", 2.0f);
        if (start == 8192)
            setParameter(processor, "bypass", 1.0f);
        fillBlock(block, start, start < 6144);
        processor.processBlock(block, midi);
        for (int channel = 0; channel < 2; ++channel)
            stream.write(reinterpret_cast<const char *>(block.getReadPointer(channel)),
                         block.getNumSamples() * static_cast<std::streamsize>(sizeof(double)));
    }
    require(stream.good(), "write reference audio");
}

void writePng(const juce::MemoryOutputStream &image, const std::filesystem::path &destination)
{
    std::ofstream stream(destination, std::ios::binary);
    stream.write(static_cast<const char *>(image.getData()), static_cast<std::streamsize>(image.getDataSize()));
    require(stream.good(), "write snapshot PNG");
}

void seedLiveState(SpaceItProcessor &processor, SpaceItEditor &editor, std::string_view state)
{
    constexpr int blockSize = 256;
    enableKey(processor);
    editor.setLiveStreamActiveForTest(true);
    juce::AudioBuffer<double> block(3, blockSize);
    juce::MidiBuffer midi;
    for (int position = 0; position < 65536; position += blockSize)
    {
        if (position == 32768)
        {
            if (state == "live-bypass")
                setParameter(processor, "bypass", 1.0f);
            if (state == "live-freeze")
                processor.requestFreeze(true);
            if (state == "live-delta")
                processor.requestMonitor(spaceit::dsp::MonitorMode::delta);
        }
        fillBlock(block, position, true);
        processor.processBlock(block, midi);
        if ((position / blockSize + 1) % 4 == 0)
            editor.advanceForTest((4.0 * blockSize) / 48000.0);
    }
    if (state == "live-freeze")
        require(processor.getFreezeStatus() == spaceit::dsp::FreezeStatus::captured, "freeze demo capture");
}

void verifySnapshot(std::string_view name, const std::filesystem::path &destination)
{
    SpaceItProcessor processor;
    SpaceItEditor editor(processor, processor);
    if (name == "bypass")
        setParameter(processor, "bypass", 1.0f);
    const auto live = name.starts_with("live-");
    if (live)
        seedLiveState(processor, editor, name);
    constexpr juce::Point<int> canvas{1280, 720};
    const auto capture = [&] {
        return live ? editor.captureLiveSnapshot(canvas) : editor.capturePreview(name == "drawer", canvas);
    };
    const auto first = capture();
    const auto second = capture();
    juce::MemoryOutputStream actual, repeated;
    juce::PNGImageFormat png;
    require(first.getBounds().getBottomRight() == canvas && second.getBounds() == first.getBounds(),
            "snapshot dimensions");
    require(png.writeImageToStream(first, actual) && png.writeImageToStream(second, repeated),
            "snapshot encoding");
    require(actual.getMemoryBlock() == repeated.getMemoryBlock(), "snapshot repeatability");
    writePng(actual, destination);
}
} // namespace

int main(int argc, char **argv)
{
    return spaceit::test::runTest([&] {
        juce::ScopedJuceInitialiser_GUI juce;
        const std::string_view mode = argc > 1 ? argv[1] : "";
        if (mode == "parameters" && argc == 2)
            verifyParameters();
        else if (mode == "audio" && argc == 3)
            renderAudio(argv[2]);
        else if (argc == 3 && (mode == "default" || mode == "drawer" || mode == "bypass" ||
                               mode == "live-bypass" || mode == "live-freeze" || mode == "live-delta"))
            verifySnapshot(mode, argv[2]);
        else
            require(false, "unknown release test mode");
        return 0;
    });
}
