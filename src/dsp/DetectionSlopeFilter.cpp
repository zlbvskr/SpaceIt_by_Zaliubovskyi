// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (c) 2026 Roman Zaliubovskyi

#include "DetectionSlopeFilter.h"
#include "KeyRange.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace spaceit::dsp
{
namespace
{
constexpr double transitionSeconds = 0.020;
// 2 sin((2i + 1) pi / (2N)) for N = 2, 4, 8, with low-Q sections first.
constexpr std::array damping{1.4142135623730951, 1.8477590650225735, 0.7653668647301796, 1.9615705608064609,
                             1.6629392246050905, 1.1111404660392044, 0.3901806440322566};
constexpr std::array<std::size_t, 4> ends{0, 1, 3, 7};
} // namespace

double DetectionEdge::Section::process(double input, SvfState &state, bool highPass) const noexcept
{
    const auto residual = input - state.ic2;
    const auto band = a1 * state.ic1 + a2 * residual;
    const auto lowPass = state.ic2 + a2 * state.ic1 + a3 * residual;
    const auto next1 = 2.0 * band - state.ic1;
    const auto next2 = 2.0 * lowPass - state.ic2;
    if (!(std::abs(next1) <= stateLimit && std::abs(next2) <= stateLimit))
    {
        state = {};
        return 0.0;
    }
    state.ic1 = std::abs(next1) < stateFloor ? 0.0 : next1;
    state.ic2 = std::abs(next2) < stateFloor ? 0.0 : next2;
    return highPass ? input - damping * band - lowPass : lowPass;
}

void DetectionEdge::prepare(double rate) noexcept
{
    sampleRate = rate;
    transitionLength = static_cast<std::size_t>(std::lround(rate * transitionSeconds));
    cutoff = 0.0;
    targetG = 0.0;
    targetMix = {1.0, 0.0, 0.0, 0.0};
    reset();
}

void DetectionEdge::reset() noexcept
{
    started = false;
    lanes = {};
    remaining = 0;
    coefficientRatio = 1.0;
    currentG = targetG;
    currentMix = targetMix;
    updateCoefficients();
}

void DetectionEdge::configure(double cutoffHz, DetectionSlope slope, bool active) noexcept
{
    const auto safeHz =
        std::clamp(std::isfinite(cutoffHz) ? cutoffHz : 20.0, 20.0, std::min(20000.0, 0.46 * sampleRate));
    const auto changedCutoff = safeHz != cutoff;
    if (changedCutoff)
    {
        cutoff = safeHz;
        targetG = std::tan(std::numbers::pi_v<double> * cutoff / sampleRate);
    }

    std::array<double, 4> mix{};
    const auto mode = std::min(static_cast<std::size_t>(slope), std::size_t{2});
    mix[active ? mode + 1 : 0] = 1.0;
    if (mix == targetMix && !changedCutoff)
        return;

    targetMix = mix;
    if (!started || transitionLength == 0)
    {
        reset();
        return;
    }

    if (currentG == 0.0)
    {
        currentG = targetG;
        updateCoefficients();
    }
    remaining = transitionLength;
    // Equal relative changes in warped frequency avoid a large first step at low cutoffs.
    coefficientRatio = std::exp(std::log(targetG / currentG) / static_cast<double>(remaining));
}

void DetectionEdge::updateCoefficients() noexcept
{
    for (std::size_t i = 0; i < sections.size(); ++i)
    {
        const auto a1 = 1.0 / (1.0 + currentG * (currentG + damping[i]));
        const auto a2 = currentG * a1;
        sections[i] = {damping[i], a1, a2, currentG * a2};
    }
}

double DetectionEdge::renderLane(double input, std::array<SvfState, sectionCount> &lane) noexcept
{
    auto output = currentMix[0] * input;
    for (std::size_t mode = 0; mode + 1 < ends.size(); ++mode)
    {
        auto filtered = input;
        for (auto index = ends[mode]; index < ends[mode + 1]; ++index)
            filtered = sections[index].process(filtered, lane[index], highPass);
        output += currentMix[mode + 1] * filtered;
    }
    return output;
}

StereoSamples DetectionEdge::process(StereoSamples samples,
                                     std::size_t channels) noexcept SPACEIT_DSP_NONBLOCKING
{
    if (channels == 0)
        return samples;

    started = true;
    if (remaining != 0)
    {
        const auto step = 1.0 / static_cast<double>(remaining--);
        if (currentG != targetG)
        {
            currentG = remaining == 0 ? targetG : currentG * coefficientRatio;
            updateCoefficients();
        }
        for (std::size_t i = 0; i < currentMix.size(); ++i)
            currentMix[i] = std::lerp(currentMix[i], targetMix[i], step);
        if (remaining == 0 && currentMix[0] == 1.0)
            lanes = {};
    }
    if (currentMix[0] == 1.0)
        return samples;

    return {renderLane(samples.left, lanes[0]), channels == 2 ? renderLane(samples.right, lanes[1]) : 0.0};
}

void DetectionSlopeFilter::prepare(double rate) noexcept
{
    low.prepare(rate);
    high.prepare(rate);
    keyChannels = 0;
    usingSelf = false;
}

void DetectionSlopeFilter::reset() noexcept
{
    low.reset();
    high.reset();
    keyChannels = 0;
    usingSelf = false;
}

void DetectionSlopeFilter::configure(const ParameterSnapshot &parameters) noexcept
{
    const auto range = projectRange({.low = parameters.rangeLowHz, .high = parameters.rangeHighHz});
    low.configure(std::exp2(range.low), parameters.lowCutSlope, !range.openLow);
    high.configure(std::exp2(range.high), parameters.highCutSlope, !range.openHigh);
}

StereoSamples DetectionSlopeFilter::process(StereoSamples samples, std::size_t channels, bool selfKey) noexcept
{
    if (channels != keyChannels || selfKey != usingSelf)
    {
        low.reset();
        high.reset();
        keyChannels = channels;
        usingSelf = selfKey;
    }

    return high.process(low.process(samples, channels), channels);
}
} // namespace spaceit::dsp
