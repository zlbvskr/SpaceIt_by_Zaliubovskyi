// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (c) 2026 Roman Zaliubovskyi

#include "RunTest.h"
#include "CallbackAllocationGuard.h"
#include "dsp/SessionState.h"
#include "plugin/SpaceItProcessor.h"

#if defined(_MSC_VER) && defined(_DEBUG)
#include <crtdbg.h>
#endif

#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string_view>

namespace
{
using spaceit::plugin::SpaceItProcessor;
using namespace spaceit::dsp;
using spaceit::test::CallbackAllocationGuard;

constexpr std::array rates{44100.0,  48000.0, 88200.0, 96000.0, 176400.0,
                           192000.0, 8000.0,  22050.0, 32000.0, 384000.0};
constexpr std::array sizes{0, 1, 7, 64, 257, 512, 8192, 8257};

void require(bool condition, const char *description)
{
    if (!condition)
        throw std::runtime_error(description);
}

#if defined(_MSC_VER) && defined(_DEBUG)
thread_local std::size_t *crtEvents = nullptr;

int __cdecl trackCrt(int type, void *, std::size_t, int, long, const unsigned char *, int)
{
    if (crtEvents != nullptr && (type == _HOOK_ALLOC || type == _HOOK_REALLOC || type == _HOOK_FREE))
        ++*crtEvents;
    return 1;
}

class DebugHeapScope
{
  public:
    DebugHeapScope() : previous(_CrtSetAllocHook(trackCrt)) {}
    ~DebugHeapScope() { _CrtSetAllocHook(previous); }

  private:
    _CRT_ALLOC_HOOK previous;
};
#endif

template <typename Sample> struct CallbackBuffers
{
    const juce::AudioBuffer<Sample> &input;
    const juce::AudioBuffer<Sample> &output;
};

template <typename Sample>
void verifyMonitor(SpaceItProcessor &processor, std::uint64_t generation,
                   const CallbackBuffers<Sample> &buffers, bool bypassed)
{
    using spaceit::plugin::MonitorSampleFrame;
    const auto &[input, output] = buffers;
    std::array<MonitorSampleFrame, 256> frames;
    spaceit::ui::MonitorStreamInfo info;
    std::size_t received = 0;
    MonitorSampleFrame last{};
    for (std::size_t count = 0; (count = processor.readMonitorStreams(generation, frames, info)) != 0;)
    {
        last = frames[count - 1];
        received += count;
    }
    const auto samples = output.getNumSamples();
    require(received == static_cast<std::size_t>(samples), "monitor frame count");
    if (samples > 7)
    {
        require(last.dryLeft == static_cast<float>(input.getSample(0, samples - 1)) &&
                    last.wetLeft == static_cast<float>(output.getSample(0, samples - 1)),
                "monitor must capture before and after output writes");
        require(((last.flags & MonitorSampleFrame::flagHostBypassed) != 0) == bypassed, "monitor bypass flag");
    }
}

struct ChannelLayout
{
    int main;
    int key;
};

void prepareLayout(SpaceItProcessor &processor, ChannelLayout channels, double rate)
{
    const std::array sets{juce::AudioChannelSet::disabled(), juce::AudioChannelSet::mono(),
                          juce::AudioChannelSet::stereo()};
    processor.releaseResources();
    auto buses = processor.getBusesLayout();
    buses.inputBuses.set(0, sets[channels.main]);
    buses.outputBuses.set(0, sets[channels.main]);
    buses.inputBuses.set(1, sets[channels.key]);
    require(processor.setBusesLayout(buses), "supported layout rejected");
    processor.prepareToPlay(rate, 64);
}

template <typename Sample> juce::AudioBuffer<Sample> callbackInput(ChannelLayout channels, int size)
{
    juce::AudioBuffer<Sample> audio(channels.main + channels.key, size);
    for (int ch = 0; ch < audio.getNumChannels(); ++ch)
        for (int i = 0; i < size; ++i)
            audio.setSample(ch, i, static_cast<Sample>(0.5 * std::sin(0.041 * (i + ch))));
    if (size < 7)
        return audio;

    constexpr auto denormal = std::numeric_limits<Sample>::denorm_min();
    constexpr auto infinity = std::numeric_limits<Sample>::infinity();
    constexpr auto nan = std::numeric_limits<Sample>::quiet_NaN();
    audio.setSample(0, 0, nan);
    audio.setSample(0, 1, infinity);
    audio.setSample(0, 2, -infinity);
    audio.setSample(0, 3, static_cast<Sample>(1000001.0));
    audio.setSample(0, 4, static_cast<Sample>(-0.0));
    audio.setSample(0, 5, denormal);
    audio.setSample(0, 6, -denormal);
    if (channels.key != 0)
        audio.setSample(channels.main, 0, nan);
    return audio;
}

template <typename Sample>
void guardedProcess(SpaceItProcessor &processor, juce::AudioBuffer<Sample> &audio, juce::MidiBuffer &noMidi,
                    bool forced)
{
    spaceit::test::AllocationCounts counts;
    std::size_t crt = 0;
    {
        CallbackAllocationGuard guard;
#if defined(_MSC_VER) && defined(_DEBUG)
        crtEvents = &crt;
#endif
        if (forced)
            processor.processBlockBypassed(audio, noMidi);
        else
            processor.processBlock(audio, noMidi);
#if defined(_MSC_VER) && defined(_DEBUG)
        crtEvents = nullptr;
#endif
        counts = guard.counts();
    }
    require(counts.allocations == 0 && counts.frees == 0 && crt == 0, "guarded callback allocated or freed");
}

template <typename Sample>
void verifyOutput(const CallbackBuffers<Sample> &buffers, ChannelLayout channels, bool forced)
{
    using Bits = std::conditional_t<sizeof(Sample) == 4, std::uint32_t, std::uint64_t>;
    const auto &[input, output] = buffers;
    for (int ch = 0; ch < output.getNumChannels(); ++ch)
    {
        for (int i = 0; i < output.getNumSamples(); ++i)
        {
            const auto value = output.getSample(ch, i);
            const auto original = input.getSample(ch, i);
            if (ch >= channels.main)
                require(std::bit_cast<Bits>(value) == std::bit_cast<Bits>(original), "aux data changed");
            else if (forced)
            {
                const auto expected = std::abs(original) <= static_cast<Sample>(1e6) ? original : Sample{};
                require(std::bit_cast<Bits>(value) == std::bit_cast<Bits>(expected), "forced dry bit mismatch");
            }
            else
                require(std::isfinite(value), "nonfinite main callback output");
        }
    }
}

template <typename Sample>
std::size_t exerciseLayout(SpaceItProcessor &processor, ChannelLayout channels, double rate,
                           juce::MidiBuffer &noMidi)
{
    prepareLayout(processor, channels, rate);
    const auto generation = processor.openAnalysis(true);
    const auto monitorGeneration = processor.openMonitorStreams();
    std::size_t callbacks = 0;
    for (const int size : sizes)
    {
        auto audio = callbackInput<Sample>(channels, size);
        const auto clean = audio;
        for (const bool forced : {false, true})
        {
            audio = clean;
            guardedProcess(processor, audio, noMidi, forced);
            ++callbacks;
            const CallbackBuffers<Sample> buffers{.input = clean, .output = audio};
            verifyMonitor(processor, monitorGeneration, buffers, forced);
            require(noMidi.isEmpty() && processor.getLatencySamples() == 0, "MIDI or latency");
            verifyOutput(buffers, channels, forced);
        }
    }
    processor.closeAnalysis(generation);
    processor.closeMonitorStreams(monitorGeneration);
    return callbacks;
}

template <typename Sample> std::size_t exercise(SpaceItProcessor &processor)
{
    std::size_t callbacks = 0;
    juce::MidiBuffer noMidi;
    for (const double rate : rates)
        for (int main = 1; main <= 2; ++main)
            for (int key = 0; key <= 2; ++key)
                callbacks += exerciseLayout<Sample>(processor, {.main = main, .key = key}, rate, noMidi);
    return callbacks;
}

void guards()
{
    require(spaceit::test::allocationGuardPositiveControl(), "C++ allocation guard positive control");
    SpaceItProcessor processor;
#if defined(_MSC_VER) && defined(_DEBUG)
    DebugHeapScope heap;
    std::size_t positiveControl = 0;
    crtEvents = &positiveControl;
    auto *memory = _malloc_dbg(57, _NORMAL_BLOCK, __FILE__, __LINE__);
    _free_dbg(memory, _NORMAL_BLOCK);
    crtEvents = nullptr;
    require(positiveControl >= 2, "Debug CRT hook positive control");
#endif
    const auto floats = exercise<float>(processor);
    const auto doubles = exercise<double>(processor);
    processor.releaseResources();
    std::cout << "direct_float_callbacks=" << floats << " direct_double_callbacks=" << doubles
              << " cpp_new_delete_events=0";
#if defined(_MSC_VER) && defined(_DEBUG)
    std::cout << " debug_crt_heap_events=0 positive_control=" << positiveControl;
#else
    std::cout << " debug_crt_heap_hook=unavailable_in_release";
#endif
    std::cout << '\n';
}

} // namespace

int main(int argc, char **argv)
{
    return spaceit::test::runTest([&] {
        const juce::ScopedJuceInitialiser_GUI juce;
        require(argc == 2, "expected case");
        const std::string_view mode{argv[1]};
        if (mode == "allocations")
            guards();
        else
            require(false, "unknown case");
        return 0;
    });
}
