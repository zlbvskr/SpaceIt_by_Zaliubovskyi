// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (c) 2026 Roman Zaliubovskyi

#include "RunTest.h"
#include "dsp/SpaceItEngine.h"
#include "reference/DspReference.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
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

double center(std::size_t band)
{
    return 20.0 * std::pow(1000.0, static_cast<double>(band) / 31.0);
}

double mixFromDb(double cutDb)
{
    return std::pow(10.0, -cutDb / 20.0) - 1.0;
}

ParameterSnapshot isolated(double frequency, double space = 100.0)
{
    return {.spacePercent = space,
            .rangeLowHz = frequency / std::exp2(0.1),
            .rangeHighHz = frequency * std::exp2(0.1)};
}

void run(SpaceItEngine &engine, std::span<const double> main, std::span<double> output,
         std::span<const double> key, std::span<const ParameterEvent> events = {})
{
    const std::array inputs{main.data()};
    const std::array outputs{output.data()};
    const std::array keys{key.data()};
    engine.process(ProcessContext<double>{inputs, outputs, {keys.data(), key.empty() ? 0u : 1u}, main.size()},
                   events);
}

std::complex<double> analytic(double frequency, double sampleRate, const std::array<double, bandCount> &mix)
{
    std::complex<double> response{1.0, 0.0};
    for (std::size_t band = 0; band < mix.size(); ++band)
        if (mix[band] != 0.0)
            response *= 1.0 + mix[band] * reference::bandpassResponse(
                                              frequency,
                                              {.centerHz = center(band), .sampleRate = sampleRate, .q = 4.3});
    return response;
}

double magnitudeDb(std::complex<double> response)
{
    return 20.0 * std::log10(std::abs(response));
}

struct ResponseScenario
{
    const char *name;
    double sampleRate;
    std::size_t first;
    std::size_t last;
};

struct ResponseErrors
{
    double peak{};
    double isolated{};
};

constexpr std::size_t warmupSamples = 8192;
constexpr std::size_t impulseSamples = 65536;

ParameterSnapshot responseControls(const ResponseScenario &scenario)
{
    if (scenario.first == scenario.last)
        return isolated(center(scenario.first));
    ParameterSnapshot controls{.spacePercent = 100.0};
    if (scenario.first == 16)
    {
        controls.rangeLowHz = center(scenario.first) / std::exp2(0.27);
        controls.rangeHighHz = center(scenario.last) * std::exp2(0.27);
    }
    return controls;
}

struct ResponseInput
{
    std::span<const double> grid;
    std::span<const double> key;
    std::span<const double> zeros;
};

void verifyMonotonicCut(const ResponseScenario &scenario, OverlapMode mode, const ResponseInput &input)
{
    std::vector<double> previousMagnitude(input.grid.size(), 1.0);
    auto discarded = reference::silence(input.zeros.size());
    for (const auto space : {0.0, 25.0, 50.0, 75.0, 100.0})
    {
        SpaceItEngine engine;
        CHECK(engine.prepare({scenario.sampleRate, 64, 1, 1, mode}));
        auto controls = responseControls(scenario);
        controls.spacePercent = space;
        const std::array step{ParameterEvent{0, controls}};
        run(engine, input.zeros, discarded, input.key.first(warmupSamples), step);
        for (std::size_t i = 0; i < input.grid.size(); ++i)
        {
            const auto magnitude =
                std::abs(analytic(input.grid[i], scenario.sampleRate, engine.analysisFrame().appliedMix));
            CHECK(std::isfinite(magnitude) && magnitude <= previousMagnitude[i] + 1e-12);
            previousMagnitude[i] = magnitude;
        }
    }
}

void verifyEngagedBands(const ResponseScenario &scenario, OverlapMode mode,
                        const std::array<double, bandCount> &mix)
{
    const auto engaged = std::ranges::count_if(mix, [](double value) { return value < 0.0; });
    CHECK(engaged > 0 && static_cast<std::size_t>(engaged) <= scenario.last - scenario.first + 1);
    for (std::size_t band = 0; band < mix.size(); ++band)
    {
        if (band < scenario.first || band > scenario.last)
            CHECK(mix[band] == 0.0);
        else if (scenario.first == scenario.last || mode == OverlapMode::raw)
            CHECK(std::abs(mix[band] - mixFromDb(12.0)) < 1e-12);
        else
            CHECK(mix[band] >= mixFromDb(12.0) - 1e-12 && mix[band] <= 0.0);
    }
}

double checkResponse(const ResponseScenario &scenario, OverlapMode mode, const ResponseInput &input)
{
    SpaceItEngine engine;
    CHECK(engine.prepare({scenario.sampleRate, 64, 1, 1, mode}));
    auto discarded = reference::silence(input.zeros.size());
    const std::array event{ParameterEvent{0, responseControls(scenario)}};
    run(engine, input.zeros, discarded, input.key.first(warmupSamples), event);
    CHECK(std::ranges::equal(discarded, input.zeros));
    const auto mix = engine.analysisFrame().appliedMix;
    verifyEngagedBands(scenario, mode, mix);

    const auto impulse = reference::impulse(impulseSamples);
    auto output = reference::silence(impulseSamples);
    run(engine, impulse, output, input.key.subspan(warmupSamples));
    CHECK(engine.analysisFrame().appliedMix == mix && engine.analysisFrame().cutStateRecoveries == 0);
    CHECK(output.front() > 0.0 && output.front() < 1.0 && engine.latencySamples() == 0);
    CHECK(std::ranges::all_of(output, [](double value) { return std::isfinite(value); }));
    double peakError = 0.0;
    for (const auto frequency : input.grid)
    {
        const auto expected = analytic(frequency, scenario.sampleRate, mix);
        const auto rendered = reference::responseFromImpulse(output, frequency, scenario.sampleRate);
        const auto error = std::abs(magnitudeDb(rendered) - magnitudeDb(expected));
        CHECK(std::isfinite(error) && std::abs(expected) <= 1.0 + 1e-12);
        CHECK(magnitudeDb(rendered) <= 1e-5);
        peakError = std::max(peakError, error);
        std::cout << scenario.name << ',' << scenario.sampleRate << ',' << frequency << ','
                  << magnitudeDb(expected) << ',' << magnitudeDb(rendered) << ',' << error << ','
                  << std::abs(expected - rendered) << '\n';
    }
    std::cerr << "fixture=" << scenario.name << " first_active_impulse_sample=0 amplitude=" << output.front()
              << '\n';
    return peakError;
}

void fixedResponse(OverlapMode mode)
{
    constexpr ResponseScenario scenarios[]{{"isolated", rate, 17, 17},
                                           {"upper", 44100.0, 31, 31},
                                           {"adjacent", rate, 16, 17},
                                           {"wide", rate, 0, 31}};
    ResponseErrors errors;
    std::cout << "fixture,rate_hz,probe_hz,analytic_db,rendered_db,error_db,complex_residual\n";
    for (const auto &scenario : scenarios)
    {
        const auto single = scenario.first == scenario.last;
        const auto key = reference::sine({.sampleCount = warmupSamples + impulseSamples,
                                          .sampleRate = scenario.sampleRate,
                                          .frequencyHz = center(single ? scenario.first : 17),
                                          .peak = 1000.0});
        const auto zeros = reference::silence(warmupSamples);
        const std::array grid{0.0,        20.0,       60.0,   120.0,   500.0,   center(16),
                              center(17), center(18), 5000.0, 10000.0, 20000.0, scenario.sampleRate * 0.5};
        const ResponseInput input{.grid = grid, .key = key, .zeros = zeros};
        verifyMonotonicCut(scenario, mode, input);
        const auto error = checkResponse(scenario, mode, input);
        errors.peak = std::max(errors.peak, error);
        if (single)
            errors.isolated = std::max(errors.isolated, error);
    }
    std::cerr << "peak_stage_error_db=" << errors.isolated << " peak_engine_error_db=" << errors.peak << '\n';
    CHECK(errors.isolated < 0.02 && errors.peak < 0.1);
}

struct PartitionInput
{
    std::span<const double> main;
    std::span<const double> key;
    std::array<ParameterEvent, 6> events;
};

std::vector<double> renderPartition(SpaceItEngine &engine, OverlapMode mode, const PartitionInput &input,
                                    std::size_t partition)
{
    CHECK(engine.prepare({rate, 64, 1, 1, mode}));
    std::vector<double> audio(input.main.begin(), input.main.end());
    const auto count = audio.size();
    std::size_t event = 0;
    std::uint32_t rng = 0x5a17u;
    for (std::size_t start = 0; start < count;)
    {
        // Zero denotes reproducible irregular partitions.
        rng = 1664525u * rng + 1013904223u;
        const auto block = partition == 0 ? 1 + (rng % 2048) : partition;
        const auto length = std::min(block, count - start);
        auto local = input.events;
        std::size_t events = 0;
        while (event < input.events.size() && input.events[event].sampleOffset < start + length)
        {
            local[events] = input.events[event++];
            local[events++].sampleOffset -= start;
        }
        run(engine, {}, {}, {});
        CHECK(engine.samplePosition() == start);
        auto inPlace = std::span(audio).subspan(start, length);
        run(engine, inPlace, inPlace, input.key.subspan(start, length), std::span(local).first(events));
        start += length;
    }
    return audio;
}

void partitionParity(OverlapMode mode)
{
    constexpr std::size_t count = 16511;
    auto main = reference::noise({.sampleCount = count, .peak = 0.4, .seed = 0x5a17});
    auto key =
        reference::sine({.sampleCount = count, .sampleRate = rate, .frequencyHz = center(17), .peak = 0.8});
    for (std::size_t i = 5000; i < 5400; ++i)
        key[i] = 0.0;
    main[1024] = std::numeric_limits<double>::quiet_NaN();
    main[1025] = std::numeric_limits<double>::infinity();
    const std::array absolute{
        ParameterEvent{0, isolated(center(17))},
        ParameterEvent{255, isolated(center(17), 52.0)},
        ParameterEvent{256, isolated(center(17), 5.0)},
        ParameterEvent{256, isolated(center(17), 75.0)},
        ParameterEvent{
            8190, ParameterSnapshot{.spacePercent = 80, .attackMs = 0.5, .releaseMs = 20.0, .selfKey = true}},
        ParameterEvent{8192, ParameterSnapshot{.spacePercent = 15, .maxCutDb = 8.0}}};

    SpaceItEngine offlineEngine;
    CHECK(offlineEngine.prepare({rate, 64, 1, 1, mode}));
    auto offline = reference::silence(count);
    run(offlineEngine, main, offline, key, absolute);
    CHECK(std::ranges::all_of(offline, [](double value) { return std::isfinite(value); }));
    CHECK(offline[1024] == 0.0 && offline[1025] == 0.0);
    CHECK(std::abs(offline[450] - main[450]) > 1e-5);
    const PartitionInput input{.main = main, .key = key, .events = absolute};
    for (const std::size_t partition : {1, 7, 64, 257, 512, 8192, 0})
    {
        SpaceItEngine engine;
        const auto audio = renderPartition(engine, mode, input, partition);
        CHECK(audio == offline && engine.samplePosition() == count);
        CHECK(engine.analysisFrame().appliedMix == offlineEngine.analysisFrame().appliedMix);
        CHECK(engine.analysisFrame().slewedCutDb == offlineEngine.analysisFrame().slewedCutDb);
        std::cout << "partition=" << partition << " samples=" << count << " peak_residual=0\n";
    }
}

void kick()
{
    constexpr auto band = std::size_t{7}; // 95.16 Hz, where the synthetic kick engages the bank.
    const auto cue = reference::kick({.sampleCount = 4800, .sampleRate = rate});
    auto output = reference::silence(cue.size());
    const auto main = reference::sine(
        {.sampleCount = cue.size(), .sampleRate = rate, .frequencyHz = center(band), .peak = 0.35});
    double previousDepth = -1.0;
    for (const auto space : {0.0, 10.0, 25.0, 50.0, 75.0, 100.0})
    {
        SpaceItEngine engine;
        CHECK(engine.prepare({rate, 64, 1, 1}));
        const std::array event{ParameterEvent{0, ParameterSnapshot{.spacePercent = space}}};
        double peakDepth = 0.0;
        std::size_t firstDb = cue.size();
        for (std::size_t start = 0; start < cue.size(); start += period)
        {
            run(engine, std::span(main).subspan(start, period), std::span(output).subspan(start, period),
                std::span(cue).subspan(start, period),
                start == 0 ? std::span<const ParameterEvent>(event) : std::span<const ParameterEvent>{});
            const auto depth = -magnitudeDb(analytic(center(band), rate, engine.analysisFrame().appliedMix));
            CHECK(std::isfinite(depth) && depth >= -1e-10);
            peakDepth = std::max(peakDepth, depth);
            if (depth >= 1.0)
                firstDb = std::min(firstDb, start);
        }
        CHECK(peakDepth >= previousDepth - 1e-10);
        if (space == 0.0)
            CHECK(output == main && peakDepth == 0.0);
        if (space == 25.0)
            CHECK(firstDb <= 960);
        previousDepth = peakDepth;
        std::cout << "space=" << space << " peak_achieved_cut_db=" << peakDepth;
        if (firstDb != cue.size())
            std::cout << " first_1db_sample=" << firstDb
                      << " first_1db_ms=" << 1000.0 * static_cast<double>(firstDb) / rate;
        std::cout << '\n';
    }
}
} // namespace

int main(int argc, char **argv)
{
    const char *name = argc >= 2 ? argv[1] : "";
    return spaceit::test::runTest(
        [&] {
            std::cout << std::setprecision(15);
            std::cerr << std::setprecision(15);
            auto mode = defaultOverlapMode;
            if (argc == 3 && std::string_view(argv[2]) == "fixed")
                mode = OverlapMode::fixed;
            else if (argc == 3 && std::string_view(argv[2]) == "raw")
                mode = OverlapMode::raw;
            else if (argc != 2)
                return 2;

            const std::string_view test{name};
            if (test == "fixed_response")
                fixedResponse(mode);
            else if (test == "event_timeline_partition_parity")
                partitionParity(mode);
            else if (test == "kick")
                kick();
            else
                return 2;
            return 0;
        },
        name);
}
