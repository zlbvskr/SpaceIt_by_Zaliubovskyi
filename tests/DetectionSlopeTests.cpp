// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (c) 2026 Roman Zaliubovskyi

#include "RunTest.h"
#include "dsp/DetectionSlopeFilter.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <map>
#include <numbers>
#include <sstream>
#include <stdexcept>
#include <string>
#include <tuple>
#include <vector>

namespace
{
using spaceit::dsp::DetectionEdge;
using spaceit::dsp::DetectionSlope;

constexpr std::size_t probesPerEdge = 10;
constexpr std::size_t expectedGroups = 72;
constexpr double toleranceDb = 0.1;

using Configuration = std::tuple<bool, int, int, double>;

struct Probe
{
    double frequency;
    double expectedDb;
};

void require(bool condition, const char *message)
{
    if (!condition)
        throw std::runtime_error(message);
}

std::map<Configuration, std::vector<Probe>> readGolden(const char *path)
{
    std::ifstream file(path);
    require(file.good(), "Cannot read detection slope goldens");
    std::string line;
    std::getline(file, line);
    require(line == "edge,sample_rate_hz,slope_db_oct,cutoff_hz,probe_hz,gain_db",
            "Unexpected detection slope golden header");

    std::map<Configuration, std::vector<Probe>> configurations;
    while (std::getline(file, line))
    {
        std::istringstream row(line);
        std::array<std::string, 6> fields;
        for (auto &field : fields)
            require(static_cast<bool>(std::getline(row, field, ',')), "Incomplete golden row");
        require(row.eof(), "Extra fields in golden row");
        require(fields[0] == "hp" || fields[0] == "lp", "Invalid edge in golden row");

        const auto rate = std::stoi(fields[1]);
        const auto slope = std::stoi(fields[2]);
        const auto cutoff = std::stod(fields[3]);
        const auto frequency = std::stod(fields[4]);
        const auto gain = std::stod(fields[5]);
        require((rate == 44100 || rate == 48000 || rate == 96000 || rate == 192000) &&
                    (slope == 12 || slope == 24 || slope == 48) &&
                    (cutoff == 20 || cutoff == 1000 || cutoff == 20000) && frequency > 0.0 &&
                    frequency < rate * 0.5 && std::isfinite(gain),
                "Invalid numeric values in golden row");
        configurations[{fields[0] == "hp", rate, slope, cutoff}].push_back({frequency, gain});
    }
    require(configurations.size() == expectedGroups, "Unexpected number of configurations");
    return configurations;
}

DetectionSlope slopeValue(int slope)
{
    switch (slope)
    {
    case 12:
        return DetectionSlope::db12;
    case 24:
        return DetectionSlope::db24;
    case 48:
        return DetectionSlope::db48;
    default:
        throw std::runtime_error("Unknown detection slope");
    }
}

struct FourierBin
{
    std::complex<double> step;
    std::complex<double> phase{1.0, 0.0};
    std::complex<double> sum{};

    void add(double value)
    {
        sum += value * phase;
        phase *= step;
    }
};

std::array<FourierBin, probesPerEdge> measure(const Configuration &configuration,
                                              const std::vector<Probe> &probes)
{
    const auto [highPass, rate, slope, cutoff] = configuration;
    require(probes.size() == probesPerEdge, "Expected ten probes per configuration");

    DetectionEdge edge(highPass);
    edge.prepare(rate);
    edge.configure(cutoff, slopeValue(slope), true);
    edge.reset();

    std::array<FourierBin, probesPerEdge> bins{};
    for (std::size_t i = 0; i < bins.size(); ++i)
        bins[i].step = std::polar(1.0, -2.0 * std::numbers::pi * probes[i].frequency / rate);

    // The slowest pole is the 20 Hz, eighth-order edge. Allow 1.5 seconds of
    // its impulse tail so that truncation stays below the deepest probe.
    const auto samples = static_cast<int>(1.5 * rate);
    for (int i = 0; i < samples; ++i)
    {
        const auto signal = i == 0 ? 1.0 : 0.0;
        const auto filtered = edge.process({signal, -0.5 * signal}, 2);
        require(std::isfinite(filtered.left) && std::abs(filtered.left) <= 1.0,
                "Unbounded detection edge impulse");
        require(std::abs(filtered.right + 0.5 * filtered.left) <= 1e-12,
                "Detection edge is not stereo-lane independent");
        for (auto &bin : bins)
            bin.add(filtered.left);
    }
    return bins;
}

constexpr std::array automationRates{44100.0, 48000.0, 96000.0, 192000.0};

struct TransitionPeaks
{
    double event{};
    double adjacentSample{};
};

void checkEdgeAutomation(double rate, bool highPass, TransitionPeaks &peaks)
{
    DetectionEdge changing(highPass);
    changing.prepare(rate);
    changing.configure(20.0, DetectionSlope::db12, true);
    constexpr std::array orders{DetectionSlope::db48, DetectionSlope::db24, DetectionSlope::db12,
                                DetectionSlope::db48};
    constexpr std::array cutoffs{20000.0, 330.0, 20.0, 9600.0};
    const auto block = static_cast<int>(0.040 * rate);
    const auto signal = [rate](int sample) {
        return 0.3 * std::sin(2.0 * std::numbers::pi * sample * 107.0 / rate) +
               0.15 * std::sin(2.0 * std::numbers::pi * sample * 311.0 / rate);
    };
    double previous{};
    for (int sample = 0; sample < block * 5; ++sample)
    {
        const auto input = signal(sample);
        const auto event = sample > 0 && sample % block == 0;
        double reference{};
        if (event)
        {
            auto unchanged = changing;
            reference = unchanged.process({input, -input}, 2).left;
            const auto index = static_cast<std::size_t>(sample / block - 1);
            changing.configure(cutoffs[index], orders[index], index != 1);
        }
        const auto value = changing.process({input, -input}, 2);
        require(std::isfinite(value.left) && std::abs(value.left) < 1.25 &&
                    std::abs(value.left + value.right) < 1e-12,
                "Non-finite, unbounded or asymmetric output under automation");
        if (event)
            peaks.event = std::max(peaks.event, std::abs(value.left - reference));
        if (sample > 0)
            peaks.adjacentSample = std::max(peaks.adjacentSample, std::abs(value.left - previous));
        previous = value.left;
    }
}

void automationTransitions()
{
    TransitionPeaks peaks;
    for (const auto rate : automationRates)
        for (const bool highPass : {false, true})
            checkEdgeAutomation(rate, highPass, peaks);
    std::cout << "Slope automation event residual " << peaks.event << " FS, largest adjacent sample step "
              << peaks.adjacentSample << " FS\n";
    require(peaks.event <= 0.01 && peaks.adjacentSample <= 0.055,
            "Detection filter produced a large transition step on the continuous two-tone fixture");
}

struct CutoffJump
{
    double rate;
    bool highPass;
    bool widening;
};

double measureCutoffJump(CutoffJump jump)
{
    const auto [rate, highPass, widening] = jump;
    DetectionEdge edge(highPass);
    edge.prepare(rate);
    edge.configure(widening ? 19000.0 : 21.0, DetectionSlope::db48, true);
    const auto event = static_cast<int>(22502.0 * rate / 44100.0);
    const auto signal = [rate](int sample) {
        return 0.5 * std::sin(2.0 * std::numbers::pi * sample * 3000.0 / rate);
    };
    for (int sample = 0; sample < event; ++sample)
        (void)edge.process({signal(sample), 0.0}, 1);
    const auto input = signal(event);
    auto unchanged = edge;
    const auto reference = unchanged.process({input, 0.0}, 1).left;
    edge.configure(widening ? 21.0 : 19000.0, DetectionSlope::db48, true);
    const auto changed = edge.process({input, 0.0}, 1).left;
    for (int sample = event + 1; sample < event + static_cast<int>(0.04 * rate); ++sample)
    {
        const auto output = edge.process({signal(sample), 0.0}, 1).left;
        require(std::isfinite(output) && std::abs(output) <= 1.25,
                "Cutoff-only jump produced an unbounded key sample");
    }
    return std::abs(changed - reference);
}

void largeCutoffTransition()
{
    double worst{};
    for (const auto rate : automationRates)
        for (const bool highPass : {true, false})
            for (const bool widening : {true, false})
                worst = std::max(worst,
                                 measureCutoffJump({.rate = rate, .highPass = highPass, .widening = widening}));
    std::cout << "48 dB/oct cutoff-only 21 Hz <-> 19 kHz worst event residual " << worst << " FS\n";
    require(worst <= 0.01, "Large cutoff-only jump produced an excessive detector sample step");
}

struct MeasurementFiles
{
    const char *golden;
    const char *output;
};

void run(const MeasurementFiles &files)
{
    std::ofstream csv;
    if (files.output != nullptr)
    {
        csv.open(files.output);
        require(csv.good(), "Cannot write raw detection slope measurements");
        csv << "edge,sample_rate_hz,slope_db_oct,cutoff_hz,probe_hz,analytic_db,measured_db,error_db\n"
            << std::setprecision(14);
    }

    double worstError{};
    bool passed = true;
    for (const auto &[configuration, probes] : readGolden(files.golden))
    {
        const auto [highPass, rate, slope, cutoff] = configuration;
        const auto bins = measure(configuration, probes);
        for (std::size_t i = 0; i < probes.size(); ++i)
        {
            const auto &probe = probes[i];
            const auto actual = 20.0 * std::log10(std::abs(bins[i].sum));
            const auto error = std::abs(actual - probe.expectedDb);
            worstError = std::max(worstError, error);
            if (files.output != nullptr)
                csv << (highPass ? "hp" : "lp") << ',' << rate << ',' << slope << ',' << cutoff << ','
                    << probe.frequency << ',' << probe.expectedDb << ',' << actual << ',' << error << '\n';

            if (!(error <= toleranceDb))
            {
                passed = false;
                std::cerr << (highPass ? "HP" : "LP") << ' ' << rate << " Hz, " << slope << " dB/oct, cutoff "
                          << cutoff << " Hz, probe " << probe.frequency << " Hz: expected " << probe.expectedDb
                          << " dB, measured " << actual << " dB\n";
            }
        }
    }

    std::cout << expectedGroups * probesPerEdge << " detection edge measurements, worst error " << worstError
              << " dB, allowed " << toleranceDb << " dB\n";
    require(passed, "Detection slope response exceeded the analytic tolerance");
}
} // namespace

int main(int argc, char **argv)
{
    return spaceit::test::runTest([&] {
        require(argc == 2 || argc == 3, "Usage: detection_slope_tests GOLDEN_CSV [MEASUREMENT_CSV]");
        run({.golden = argv[1], .output = argc == 3 ? argv[2] : nullptr});
        automationTransitions();
        largeCutoffTransition();
        return 0;
    });
}
