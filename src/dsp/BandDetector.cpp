// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (c) 2026 Roman Zaliubovskyi

#include "BandDetector.h"

#include <algorithm>
#include <cmath>

namespace spaceit::dsp
{
namespace
{
constexpr double minHz = 20.0;
constexpr double maxHz = 20000.0;
constexpr double floorPower = 1e-12;
constexpr double riseSeconds = 0.002;
constexpr double fallSeconds = 0.012;
} // namespace

double BandDetector::Band::process(double input, SvfState &lane, std::uint32_t &recoveries) const noexcept
{
    double filtered{};
    if (!coefficients.process(input, lane, filtered))
        countRecovery(recoveries);
    return filtered;
}

void BandDetector::prepare(double sampleRate) noexcept
{
    risingCoefficient = -std::expm1(-1.0 / (riseSeconds * sampleRate));
    fallingCoefficient = -std::expm1(-1.0 / (fallSeconds * sampleRate));
    const auto upper = std::min(maxHz, 0.46 * sampleRate);
    activeBands = 0;
    for (std::size_t i = 0; i < bands.size(); ++i)
    {
        const auto center =
            minHz * std::pow(maxHz / minHz, static_cast<double>(i) / static_cast<double>(bands.size() - 1));
        centersHz[i] = center;
        centersLog2Hz[i] = std::log2(center);
        if (center > upper)
            continue;
        bands[i].coefficients = SvfBandpass::forCenter(center, sampleRate);
        ++activeBands;
    }
    reset();
}

void BandDetector::clearHistory() noexcept
{
    for (auto &band : bands)
    {
        band.lanes = {};
        band.power = 0.0;
    }
}

void BandDetector::reset() noexcept
{
    clearHistory();
    keyChannels = 0;
    usingSelf = false;
    stateRecoveries = 0;
    frame = {};
    frame.validBandCount = activeBands;
}

void BandDetector::release() noexcept
{
    activeBands = 0;
    reset();
}

void BandDetector::processSample(StereoSamples samples, std::size_t channels, bool selfKey) noexcept
{
    if (keyChannels != channels || usingSelf != selfKey)
    {
        clearHistory();
        keyChannels = channels;
        usingSelf = selfKey;
    }
    if (channels == 0)
        return;

    for (std::size_t i = 0; i < activeBands; ++i)
    {
        auto &band = bands[i];
        const auto l = band.process(samples.left, band.lanes[0], stateRecoveries);
        auto power = l * l;
        if (channels == 2)
        {
            const auto r = band.process(samples.right, band.lanes[1], stateRecoveries);
            power = 0.5 * (power + r * r);
        }
        const auto coefficient = power > band.power ? risingCoefficient : fallingCoefficient;
        band.power += coefficient * (power - band.power);
        if (band.power < stateFloor * stateFloor)
            band.power = 0.0;
    }
}

AnalysisFrame &BandDetector::sampleFrame(std::uint64_t position, const Control &control) noexcept
{
    const auto range = projectRange(control.range);
    const auto thresholdDb = control.thresholdDb;
    const auto threshold = std::isfinite(thresholdDb) ? std::clamp(thresholdDb, -72.0, -12.0) : -45.0;
    bool hasSignal = false;
    for (std::size_t i = 0; i < activeBands; ++i)
    {
        const auto power = bands[i].power;
        const auto level = 10.0 * std::log10(std::max(power, floorPower));
        const auto weight = range.weight(centersLog2Hz[i]);
        hasSignal |= power > floorPower;
        frame.levelDb[i] = level;
        frame.rangeWeight[i] = weight;
        frame.activity[i] = smoothStep((level - threshold) / 12.0) * weight;
    }
    frame.samplePosition = position;
    frame.stateRecoveries = stateRecoveries;
    frame.keyStatus =
        keyChannels == 0 ? KeyStatus::disabled : (hasSignal ? KeyStatus::active : KeyStatus::waiting);
    return frame;
}
} // namespace spaceit::dsp
