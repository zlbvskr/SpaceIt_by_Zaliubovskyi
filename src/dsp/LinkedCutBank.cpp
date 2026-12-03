// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (c) 2026 Roman Zaliubovskyi

#include "LinkedCutBank.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace spaceit::dsp
{
namespace
{
constexpr double holdSeconds = 0.003;
constexpr double rearmRiseDb = 0.01;
constexpr double snapDb = 0.001;
constexpr double stereoFadeSeconds = 0.020;

double bounded(double value, double low, double high, double fallback) noexcept
{
    return std::isfinite(value) ? std::clamp(value, low, high) : fallback;
}

StereoSamples rotate(StereoSamples lanes) noexcept
{
    constexpr auto norm = std::numbers::sqrt2_v<double> * 0.5;
    return {(lanes.left + lanes.right) * norm, (lanes.left - lanes.right) * norm};
}

double interpolateMix(double start, double target, double fraction) noexcept
{
    if (start == target || fraction == 1.0)
        return target;
    // Mix endpoints are finite in [-1, 0] and the fraction is in (0, 1).
    const auto value = start + fraction * (target - start);
    return start < target ? std::min(value, target) : std::max(value, target);
}
} // namespace

void LinkedCutBank::prepare(double rate, const std::array<double, bandCount> &centers, std::size_t validBands,
                            OverlapMode mode) noexcept
{
    sampleRate = rate;
    activeBands = validBands;
    overlapMode = mode;
    if (mode == OverlapMode::fixed)
        overlap.prepare(rate, centers, validBands);
    holdSamples = static_cast<std::size_t>(std::lround(rate * holdSeconds));
    transitionSamples = static_cast<std::size_t>(std::lround(rate * stereoFadeSeconds));
    for (std::size_t i = 0; i < activeBands; ++i)
        bands[i].coefficients = SvfBandpass::forCenter(centers[i], sampleRate);
    reset();
}

void LinkedCutBank::reset() noexcept
{
    for (auto &band : bands)
        band = Band{.coefficients = band.coefficients};
    branches = {};
    recoveries = 0;
    currentChannels = 0;
    primary = 0;
    transitionRemaining = 0;
    secondaryWeight = 0.0;
    basisInitialized = false;
}

void LinkedCutBank::trackChannels(std::size_t channels) noexcept
{
    if (channels == currentChannels)
        return;
    for (auto &branch : branches)
    {
        branch.states = {};
        branch.midSide = false;
        branch.focus = 0.0;
        // Mono renders before the next control tick on an unexpected layout change.
        for (std::size_t i = 0; i < activeBands; ++i)
            setTargets(branch, i, true);
    }
    currentChannels = channels;
    transitionRemaining = 0;
    secondaryWeight = 0.0;
    basisInitialized = false;
}

void LinkedCutBank::setTargets(Branch &branch, std::size_t i, bool seed) noexcept
{
    const auto fullExponent = -bands[i].cutDb * (std::numbers::ln10_v<double> / 20.0);
    const auto full = std::expm1(fullExponent);
    const auto focus = branch.focus;
    const auto left = focus > 0.0 ? std::expm1(fullExponent * (1.0 - focus)) : full;
    const auto right = focus < 0.0 ? std::expm1(fullExponent * (1.0 + focus)) : full;
    auto &a = branch.mixes[0][i];
    auto &b = branch.mixes[1][i];
    a = seed ? Mix{left, left, left} : Mix{a.current, a.current, left};
    b = seed ? Mix{right, right, right} : Mix{b.current, b.current, right};
}

void LinkedCutBank::updateBasis(const ParameterSnapshot &parameters) noexcept
{
    const auto focus = currentChannels == 2 ? bounded(parameters.focus, -100.0, 100.0, 0.0) * 0.01 : 0.0;
    const auto midSide = focus != 0.0 && parameters.midSide;
    auto &active = branches[primary];
    if (!basisInitialized)
    {
        active.focus = focus;
        active.midSide = midSide;
        basisInitialized = true;
        return;
    }
    // Finish the current fade. The latest descriptor at the next tick owns the next fade.
    if (transitionRemaining != 0 || (active.focus == focus && active.midSide == midSide))
        return;
    auto &next = branches[1 - primary];
    next = active;
    if (active.midSide != midSide)
    {
        for (std::size_t i = 0; i < activeBands; ++i)
        {
            auto &a = next.states[0][i];
            auto &b = next.states[1][i];
            const auto s1 = rotate({a.ic1, b.ic1});
            const auto s2 = rotate({a.ic2, b.ic2});
            a = {s1.left, s2.left};
            b = {s1.right, s2.right};
        }
    }
    next.focus = focus;
    next.midSide = midSide;
    for (std::size_t i = 0; i < activeBands; ++i)
        setTargets(next, i, true);
    transitionRemaining = transitionSamples;
}

std::size_t LinkedCutBank::advanceHold(Band &band, double target, const EnvelopeStep &step) const noexcept
{
    if (!band.holdArmed)
    {
        band.rearmLowDb = std::min(band.rearmLowDb, target);
        if (target - band.rearmLowDb >= rearmRiseDb)
            band.holdArmed = true;
    }
    if (band.holdArmed && target < band.previousTargetDb)
    {
        band.holdArmed = false;
        band.rearmLowDb = target;
        band.holdRemaining = holdSamples;
        // Hold starts at this tick. The preceding interval cannot consume it.
        return 0;
    }
    const auto held = std::min(step.elapsed, band.holdRemaining);
    band.holdRemaining -= held;
    return step.elapsed - held;
}

void LinkedCutBank::advanceEnvelope(Band &band, double target, const EnvelopeStep &step) const noexcept
{
    const auto releaseSamples = advanceHold(band, target, step);
    if (target >= band.cutDb)
        band.cutDb = std::min(target, band.cutDb + step.attackStep);
    else if (releaseSamples > 0)
    {
        const auto release = releaseSamples == step.elapsed
                                 ? step.fullRelease
                                 : -std::expm1(static_cast<double>(releaseSamples) * step.releasePerSample);
        band.cutDb += release * (target - band.cutDb);
    }
    if (target == 0.0 && band.cutDb <= snapDb)
        band.cutDb = 0.0;
    band.previousTargetDb = target;
}

void LinkedCutBank::updateTargets(AnalysisFrame &frame, const ParameterSnapshot &values,
                                  const std::array<double, bandCount> &activity, std::size_t elapsed) noexcept
{
    updateBasis(values);
    constexpr ParameterSnapshot defaults{};
    const auto ceiling = bounded(values.maxCutDb, 1.0, 18.0, defaults.maxCutDb);
    const auto space = bounded(values.spacePercent, 0.0, 100.0, defaults.spacePercent) * 0.01;
    const auto depth = ceiling * std::pow(space, 1.25);
    const auto attackMs = bounded(values.attackMs, 0.5, 60.0, defaults.attackMs);
    const auto releaseMs = bounded(values.releaseMs, 20.0, 600.0, defaults.releaseMs);
    const auto attackStep = ceiling * static_cast<double>(elapsed) * 1000.0 / (sampleRate * attackMs);
    const auto releasePerSample = -1000.0 / (sampleRate * releaseMs);
    const EnvelopeStep step{.elapsed = elapsed,
                            .attackStep = attackStep,
                            .releasePerSample = releasePerSample,
                            .fullRelease = -std::expm1(static_cast<double>(elapsed) * releasePerSample)};
    if (overlapMode == OverlapMode::fixed)
    {
        std::array<double, bandCount> desired{};
        for (std::size_t i = 0; i < activeBands; ++i)
            desired[i] = depth * activity[i];
        frame.requestedCutDb = overlap.apply(desired, ceiling);
    }
    for (std::size_t i = 0; i < activeBands; ++i)
    {
        auto &band = bands[i];
        const auto target = overlapMode == OverlapMode::fixed ? frame.requestedCutDb[i] : depth * activity[i];
        advanceEnvelope(band, target, step);
        setTargets(branches[primary], i, false);
        if (transitionRemaining != 0)
            setTargets(branches[1 - primary], i, false);
        frame.requestedCutDb[i] = target;
        frame.slewedCutDb[i] = band.cutDb;
    }
}

double LinkedCutBank::renderLane(Branch &branch, double input, Lane lane) noexcept
{
    auto output = input;
    const auto index = static_cast<std::size_t>(lane);
    auto &states = branch.states[index];
    const auto &mixes = branch.mixes[index];
    for (std::size_t i = 0; i < activeBands; ++i)
    {
        double filtered{};
        if (!bands[i].coefficients.process(output, states[i], filtered))
        {
            states = {};
            countRecovery(recoveries);
            return input;
        }
        if (mixes[i].current != 0.0)
            output += mixes[i].current * filtered;
        if (!(std::abs(output) <= stateLimit))
        {
            states = {};
            countRecovery(recoveries);
            return input;
        }
    }
    return output;
}

StereoSamples LinkedCutBank::renderBranch(Branch &branch, StereoSamples dry, double fraction) noexcept
{
    auto &left = branch.mixes[0];
    auto &right = branch.mixes[1];
    bool cutting = false;
    for (std::size_t i = 0; i < activeBands; ++i)
    {
        left[i].current = interpolateMix(left[i].start, left[i].target, fraction);
        right[i].current =
            branch.focus == 0.0 ? left[i].current : interpolateMix(right[i].start, right[i].target, fraction);
        cutting |= left[i].current != 0.0 || (currentChannels == 2 && right[i].current != 0.0);
    }
    const auto basis = branch.midSide ? rotate(dry) : dry;
    const StereoSamples wet{renderLane(branch, basis.left, Lane::left),
                            currentChannels == 2 ? renderLane(branch, basis.right, Lane::right) : 0.0};
    if (!cutting)
        return dry;
    return branch.midSide ? rotate(wet) : wet;
}

StereoSamples LinkedCutBank::render(StereoSamples dry, double fraction) noexcept
{
    const auto wet = renderBranch(branches[primary], dry, fraction);
    if (transitionRemaining == 0)
        return wet;
    const auto next = renderBranch(branches[1 - primary], dry, fraction);
    --transitionRemaining;
    if (transitionRemaining == 0)
    {
        primary = 1 - primary;
        secondaryWeight = 0.0;
        return next;
    }
    secondaryWeight = 1.0 - static_cast<double>(transitionRemaining) / static_cast<double>(transitionSamples);
    return {wet.left == next.left ? wet.left : std::lerp(wet.left, next.left, secondaryWeight),
            wet.right == next.right ? wet.right : std::lerp(wet.right, next.right, secondaryWeight)};
}

void LinkedCutBank::writeFrame(AnalysisFrame &frame) const noexcept
{
    frame.secondaryWetWeight = secondaryWeight;
    for (std::size_t index = 0; index < frame.wetBranches.size(); ++index)
    {
        auto &branchFrame = frame.wetBranches[index];
        if (index == 1 && secondaryWeight == 0.0)
        {
            branchFrame = {};
            continue;
        }
        const auto &branch = branches[index == 0 ? primary : 1 - primary];
        branchFrame.midSide = branch.midSide;
        for (std::size_t i = 0; i < activeBands; ++i)
            for (std::size_t lane = 0; lane < 2; ++lane)
                branchFrame.appliedMix[lane][i] = branch.mixes[lane][i].current;
    }
    for (std::size_t i = 0; i < activeBands; ++i)
        frame.appliedMix[i] = frame.normalWetWeight != 0.0 ? branches[primary].mixes[0][i].current : 0.0;
    frame.cutStateRecoveries = recoveries;
}
} // namespace spaceit::dsp
