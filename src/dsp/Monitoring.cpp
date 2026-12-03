// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (c) 2026 Roman Zaliubovskyi

#include "Monitoring.h"
#include "SvfBandpass.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>

namespace spaceit::dsp
{
namespace
{
constexpr double transitionSeconds = 0.010;

double mixSample(double from, double to, double weight) noexcept
{
    if (weight == 0.0 || from == to)
        return from;
    return weight == 1.0 ? to : from + weight * (to - from);
}

double previewCoefficient(double log2Hz, double rate) noexcept
{
    const auto hz = std::min(std::exp2(log2Hz), 0.46 * rate);
    const auto g = std::tan(std::numbers::pi * hz / rate);
    return g / (1.0 + g);
}
} // namespace

double Monitoring::SampleRamp::advance(std::size_t length, double step) noexcept
{
    --remaining;
    return remaining == 0 ? 1.0 : static_cast<double>(length - remaining) * step;
}

void Monitoring::prepare(double rate) noexcept
{
    sampleRate = rate;
    rampLength = static_cast<std::size_t>(std::lround(transitionSeconds * rate));
    rampStep = 1.0 / static_cast<double>(rampLength);
    reset();
}

void Monitoring::reset() noexcept
{
    pluginBypassed = false;
    wetGain = wetGainFrom = 1.0;
    bypassRamp = {};
    requested = targetMode = MonitorMode::normal;
    listenInvalidated = false;
    monitorFrom = monitorWeights = {};
    monitorRamp = {};
    previousEdges = {};
    previousRange = projectRange(previousEdges);
    rangeFrom = rangeTarget = range = {};
    rangeRamp = {};
    previewLanes = {};
    lastPreview = {};
    previewMainChannels = previewKeyChannels = 0;
    holdPreview = false;
    previewRecoveries = 0;
}

void Monitoring::setRequestedMonitor(MonitorMode mode) noexcept
{
    requested = mode;
    listenInvalidated = false;
}

void Monitoring::updateControl(KeyRangeHz edges, std::size_t keyChannels) noexcept
{
    if (requested == MonitorMode::listenSC && (keyChannels == 0 || listenInvalidated))
        setRequestedMonitor(MonitorMode::normal);

    if (edges == previousEdges)
        return;

    previousEdges = edges;
    const auto projected = projectRange(edges);
    if (projected.low == previousRange.low && projected.high == previousRange.high)
        return;
    previousRange = projected;
    rangeFrom = range;
    rangeTarget = {
        {projected.openLow ? range.highPass.coefficient : previewCoefficient(projected.low, sampleRate),
         projected.openLow ? 0.0 : 1.0},
        {projected.openHigh ? range.lowPass.coefficient : previewCoefficient(projected.high, sampleRate),
         projected.openHigh ? 0.0 : 1.0},
    };
    rangeRamp.remaining = rampLength;
}

void Monitoring::setPluginBypassed(bool bypassed) noexcept
{
    if (pluginBypassed != bypassed)
    {
        pluginBypassed = bypassed;
        wetGainFrom = wetGain;
        bypassRamp.remaining = rampLength;
    }
}

void Monitoring::advanceMonitor(MonitorMode mode) noexcept
{
    if (targetMode != mode)
    {
        targetMode = mode;
        monitorFrom = monitorWeights;
        monitorRamp.remaining = rampLength;
    }

    if (monitorRamp.remaining != 0)
    {
        const auto fraction = monitorRamp.advance(rampLength, rampStep);
        monitorWeights.listen =
            std::lerp(monitorFrom.listen, targetMode == MonitorMode::listenSC ? 1.0 : 0.0, fraction);
        monitorWeights.delta =
            std::min(1.0 - monitorWeights.listen,
                     std::lerp(monitorFrom.delta, targetMode == MonitorMode::delta ? 1.0 : 0.0, fraction));
    }
}

void Monitoring::advanceRange() noexcept
{
    if (rangeRamp.remaining == 0)
        return;

    const auto fraction = rangeRamp.advance(rampLength, rampStep);
    range.highPass.coefficient =
        std::lerp(rangeFrom.highPass.coefficient, rangeTarget.highPass.coefficient, fraction);
    range.highPass.mix = std::lerp(rangeFrom.highPass.mix, rangeTarget.highPass.mix, fraction);
    range.lowPass.coefficient =
        std::lerp(rangeFrom.lowPass.coefficient, rangeTarget.lowPass.coefficient, fraction);
    range.lowPass.mix = std::lerp(rangeFrom.lowPass.mix, rangeTarget.lowPass.mix, fraction);
}

bool Monitoring::applyEdge(double &input, double &memory, PreviewEdge edge, bool highPass) noexcept
{
    if (edge.mix == 0.0)
    {
        memory = 0.0;
        return true;
    }

    // Bilinear first-order section in integrator form. Its pole is 1 - 2 * coefficient.
    const auto increment = edge.coefficient * (input - memory);
    const auto low = memory + increment;
    const auto next = low + increment;
    if (!(std::abs(next) <= stateLimit))
        return false;

    memory = std::abs(next) < stateFloor ? 0.0 : next;
    input = mixSample(input, highPass ? input - low : low, edge.mix);
    return true;
}

double Monitoring::filterPreview(double input, PreviewLane &lane) noexcept
{
    if (applyEdge(input, lane.highPassMemory, range.highPass, true) &&
        applyEdge(input, lane.lowPassMemory, range.lowPass, false))
        return input;

    lane = {};
    countRecovery(previewRecoveries);
    return 0.0;
}

void Monitoring::updatePreview(StereoSamples key, Channels channels) noexcept
{
    if (previewMainChannels != channels.main || previewKeyChannels != channels.key)
    {
        previewLanes = {};
        previewMainChannels = channels.main;
        previewKeyChannels = channels.key;
    }

    const auto mappedLeft = channels.main == 1 && channels.key == 2 ? 0.5 * (key.left + key.right) : key.left;
    lastPreview.left = filterPreview(mappedLeft, previewLanes[0]);
    if (channels.main == 2)
        lastPreview.right = channels.key == 2 ? filterPreview(key.right, previewLanes[1]) : lastPreview.left;
}

double Monitoring::selectMonitor(LaneInput input, MonitorWeights weights) noexcept
{
    const auto [dry, wet, preview] = input;
    const auto normal = wet == dry ? dry : wet;
    if (weights.listen == 1.0)
        return preview;
    if (weights.delta == 0.0)
        return mixSample(normal, preview, weights.listen);

    const auto residual = dry - wet;
    if (weights.delta == 1.0)
        return residual;
    if (weights.listen == 0.0)
        return mixSample(normal, residual, weights.delta);

    const auto difference = weights.listen * (preview - normal) + weights.delta * (residual - normal);
    return difference == 0.0 ? normal : normal + difference;
}

StereoSamples Monitoring::process(const Input &input, Channels channels, bool forcedBypass) noexcept
{
    const auto &[dry, wet, key] = input;
    if (channels.key == 0)
    {
        listenInvalidated |= requested == MonitorMode::listenSC;
        // Keep the last available preview sample during the outgoing crossfade.
        holdPreview |= monitorWeights.listen > 0.0;
    }
    const auto nextMode = listenInvalidated ? MonitorMode::normal : requested;
    if (nextMode == MonitorMode::listenSC)
        holdPreview = false;

    advanceMonitor(nextMode);
    advanceRange();
    if (bypassRamp.remaining != 0)
        wetGain = std::lerp(wetGainFrom, pluginBypassed ? 0.0 : 1.0, bypassRamp.advance(rampLength, rampStep));

    if (monitorWeights.listen > 0.0)
    {
        if (channels.key > 0 && !holdPreview)
            updatePreview(key, channels);
    }
    else if (previewKeyChannels != 0)
    {
        previewLanes = {};
        lastPreview = {};
        previewMainChannels = previewKeyChannels = 0;
    }

    if (forcedBypass || wetGain == 0.0)
        return dry;

    const auto left =
        selectMonitor({.dry = dry.left, .wet = wet.left, .preview = lastPreview.left}, monitorWeights);
    const auto right =
        channels.main == 2
            ? selectMonitor({.dry = dry.right, .wet = wet.right, .preview = lastPreview.right}, monitorWeights)
            : 0.0;
    if (wetGain == 1.0)
        return {left, right};

    return {mixSample(dry.left, left, wetGain), mixSample(dry.right, right, wetGain)};
}

void Monitoring::writeFrame(AnalysisFrame &frame, bool hostBypassed) const noexcept
{
    // The normal response uses the plug-in wet blend even during audition.
    frame.normalWetWeight = hostBypassed ? 0.0 : wetGain;
    frame.listenWeight = monitorWeights.listen * frame.normalWetWeight;
    frame.deltaWeight = monitorWeights.delta * frame.normalWetWeight;
    frame.monitorMode = hostBypassed || pluginBypassed ? MonitorMode::normal : targetMode;
    frame.stateRecoveries +=
        std::min(previewRecoveries, std::numeric_limits<std::uint32_t>::max() - frame.stateRecoveries);
}
} // namespace spaceit::dsp
