// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (c) 2026 Roman Zaliubovskyi

#include "RunTest.h"
#include "dsp/AnalysisFrame.h"
#include "dsp/SpaceItEngine.h"
#include "reference/DspReference.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace
{
using namespace spaceit;
using namespace spaceit::dsp;
constexpr double rate = 48000.0;
constexpr std::size_t period = 16;

void require(bool condition, const char *description)
{
    if (!condition)
        throw std::runtime_error(description);
}

#define CHECK(condition) require((condition), #condition)

double nominalCenter(std::size_t band)
{
    return 20.0 * std::pow(1000.0, static_cast<double>(band) / 31.0);
}

void run(SpaceItEngine &engine, std::span<const double> main, std::span<double> output,
         std::span<const double> left = {}, std::span<const double> right = {},
         std::span<const ParameterEvent> events = {})
{
    const std::array input{main.data()};
    const std::array out{output.data()};
    const std::array key{left.data(), right.data()};
    const std::size_t keyCount = left.empty() ? 0 : (right.empty() ? 1 : 2);
    engine.process(ProcessContext<double>{input, out, {key.data(), keyCount}, main.size(), true}, events);
}

constexpr std::size_t levelFixtureSamples = 24000;

std::vector<double> detectorKey(double center)
{
    auto key = reference::sine(
        {.sampleCount = levelFixtureSamples, .sampleRate = rate, .frequencyHz = center, .peak = 0.025});
    key[15] = std::numeric_limits<double>::quiet_NaN();
    key[16] = std::numeric_limits<double>::infinity();
    key[17] = -1.1e6;
    return key;
}

void levels()
{
    constexpr auto count = levelFixtureSamples;
    const auto main = reference::silence(count);
    auto output = main;
    const auto rise = std::exp(-1.0 / (0.002 * rate));
    const auto fall = std::exp(-1.0 / (0.012 * rate));
    double peakError = 0.0;
    double peakActivityError = 0.0;
    std::size_t frames = 0;
    for (const std::size_t band : {0, 17, 31})
    {
        const auto center = nominalCenter(band);
        const auto key = detectorKey(center);
        reference::FrozenBandpass oracle({.centerHz = center, .sampleRate = rate, .q = 4.3});
        SpaceItEngine engine;
        CHECK(engine.prepare({rate, 64, 1, 1}));
        double smoothed = 0.0;
        double expectedDb = 0.0;
        std::size_t begin = 0;
        for (std::size_t i = 0; i < count; ++i)
        {
            const auto sample = (i >= 15 && i <= 17) ? 0.0 : key[i];
            const auto filtered = oracle.process(sample);
            const auto power = filtered * filtered;
            smoothed = power + (smoothed - power) * (power > smoothed ? rise : fall);
            if (i % period != 0)
                continue;
            expectedDb = 10.0 * std::log10(std::max(smoothed, 1e-12));
            const auto fraction = std::clamp((expectedDb + 45.0) / 12.0, 0.0, 1.0);
            const auto expectedActivity = 3.0 * fraction * fraction - 2.0 * fraction * fraction * fraction;
            const auto length = i + 1 - begin;
            run(engine, std::span(main).subspan(begin, length), std::span(output).subspan(begin, length),
                std::span(key).subspan(begin, length));
            const auto &frame = engine.analysisFrame();
            CHECK(frame.samplePosition == i && frame.stateRecoveries == 0);
            CHECK(std::isfinite(frame.levelDb[band]) && std::isfinite(frame.activity[band]));
            peakError = std::max(peakError, std::abs(frame.levelDb[band] - expectedDb));
            peakActivityError = std::max(peakActivityError, std::abs(frame.activity[band] - expectedActivity));
            ++frames;
            begin = i + 1;
        }
        std::cout << "center_hz=" << center << " last_tick_dbfs=" << expectedDb << '\n';
    }
    std::cout << "trace_frames=" << frames << " peak_error_db=" << peakError
              << " peak_activity_error=" << peakActivityError << '\n';
    CHECK(peakError < 2e-6 && peakActivityError < 1e-7);
    CHECK(output == main);
}

} // namespace

int main(int argc, char **argv)
{
    const char *name = argc == 2 ? argv[1] : "";
    return spaceit::test::runTest(
        [&] {
            std::cout << std::setprecision(12);
            if (std::string_view{name} != "levels")
                return 2;
            levels();
            return 0;
        },
        name);
}
