// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (c) 2026 Roman Zaliubovskyi

#include "SpaceItEngine.h"
#include "AnalysisTransport.h"

#include <algorithm>
#include <cmath>

namespace spaceit::dsp
{
namespace
{
constexpr double minimumSampleRate = 8000.0;
constexpr double maximumSampleRate = 384000.0;
constexpr double maximumMagnitude = 1e6;
constexpr double editorFramesPerSecond = 60.0;

template <AudioSample Sample> bool validSample(Sample input) noexcept
{
    return std::abs(input) <= static_cast<Sample>(maximumMagnitude);
}

template <AudioSample Sample> Sample drySample(Sample input) noexcept
{
    return validSample(input) ? input : Sample{};
}

template <AudioSample Sample>
StereoSamples readKey(std::span<const Sample *const> key, std::size_t offset) noexcept
{
    return {key.empty() ? Sample{} : drySample(key[0][offset]),
            key.size() == 2 ? drySample(key[1][offset]) : Sample{}};
}

bool validEvents(std::span<const ParameterEvent> events, std::size_t sampleCount) noexcept
{
    std::size_t previous = 0;
    for (const auto &event : events)
    {
        if (event.sampleOffset < previous || event.sampleOffset >= sampleCount)
            return false;
        previous = event.sampleOffset;
    }
    return true;
}

template <class Plane> bool hasNullPlane(std::span<Plane> planes) noexcept
{
    return std::ranges::find(planes, nullptr) != planes.end();
}

template <AudioSample Sample> bool validContext(const ProcessContext<Sample> &context) noexcept
{
    const auto channels = context.mainInput.size();
    if (context.sampleCount == 0 || channels == 0 || channels > 2 || context.mainOutput.size() != channels ||
        context.keyInput.size() > 2)
        return false;
    if (hasNullPlane(context.mainInput) || hasNullPlane(context.mainOutput) || hasNullPlane(context.keyInput))
        return false;
    return channels == 1 || context.mainOutput[0] != context.mainOutput[1];
}
} // namespace

bool SpaceItEngine::prepare(const PrepareSpec &spec) noexcept
{
    const auto valid = spec.sampleRate >= minimumSampleRate && spec.sampleRate <= maximumSampleRate &&
                       spec.nominalBlockSize > 0 && spec.mainChannels >= 1 && spec.mainChannels <= 2 &&
                       spec.keyChannels <= 2;
    if (!valid)
    {
        release();
        return false;
    }

    detectionSlope.prepare(spec.sampleRate);
    detectionSlope.configure(parameters);
    detector.prepare(spec.sampleRate);
    displayMain.prepare(spec.sampleRate);
    const auto validBands = detector.analysisFrame().validBandCount;
    cutBank.prepare(spec.sampleRate, detector.bandCentersHz(), validBands, spec.overlapMode);
    freeze.prepare({.sampleRate = spec.sampleRate, .availableBands = validBands});
    monitor.prepare(spec.sampleRate);
    sampleRate = spec.sampleRate;
    editorPeriod = static_cast<std::size_t>(std::lround(sampleRate / editorFramesPerSecond));
    editorGeneration = 0;
    controlPeriod = static_cast<std::size_t>(std::clamp(std::lround(spec.sampleRate / 3000.0), 8L, 64L));
    position = 0;
    samplesUntilControl = 0;
    prepared = true;
    return true;
}

void SpaceItEngine::reset() noexcept
{
    position = 0;
    samplesUntilControl = 0;
    detectionSlope.reset();
    detector.reset();
    editorGeneration = 0;
    cutBank.reset();
    freeze.reset();
    monitor.reset();
}

void SpaceItEngine::release() noexcept
{
    prepared = false;
    position = 0;
    samplesUntilControl = 0;
    detectionSlope.reset();
    detector.release();
    cutBank.reset();
    freeze.release();
    monitor.reset();
}

void SpaceItEngine::requestFreeze(bool enabled) noexcept
{
    freeze.request(enabled, position);
}
void SpaceItEngine::requestMonitor(MonitorMode mode) noexcept
{
    monitor.setRequestedMonitor(mode);
}
void SpaceItEngine::restoreFrozenShape(const FrozenShape &shape) noexcept
{
    freeze.restore(shape);
}
const FrozenShape &SpaceItEngine::frozenShape() const noexcept
{
    return freeze.shape();
}
FreezeStatus SpaceItEngine::freezeStatus() const noexcept
{
    return freeze.status();
}
MonitorMode SpaceItEngine::requestedMonitor() const noexcept
{
    return monitor.requestedMode();
}

AnalysisTransport::Request SpaceItEngine::beginEditorBlock(AnalysisTransport *editor) noexcept
    SPACEIT_DSP_NONBLOCKING
{
    auto request = prepared && editor != nullptr ? editor->currentRequest() : AnalysisTransport::Request{};
    if (request.generation != editorGeneration)
    {
        editorGeneration = request.generation;
        nextEditorSample = position;
        if (request.includeMain)
            displayMain.reset();
    }
    return request;
}

void SpaceItEngine::applyEventsAt(std::span<const ParameterEvent> events, std::size_t &nextEvent,
                                  std::size_t offset) noexcept SPACEIT_DSP_NONBLOCKING
{
    while (nextEvent < events.size() && events[nextEvent].sampleOffset == offset)
    {
        const auto &next = events[nextEvent++].values;
        if (next.rangeLowHz != parameters.rangeLowHz || next.rangeHighHz != parameters.rangeHighHz ||
            next.lowCutSlope != parameters.lowCutSlope || next.highCutSlope != parameters.highCutSlope)
            detectionSlope.configure(next);
        parameters = next;
    }
}

AnalysisFrame *SpaceItEngine::updateDetectorControl(std::size_t keyChannels) noexcept SPACEIT_DSP_NONBLOCKING
{
    if (samplesUntilControl != 0)
        return nullptr;
    const KeyRangeHz range{.low = parameters.rangeLowHz, .high = parameters.rangeHighHz};
    auto &tick = detector.sampleFrame(position, {.range = range, .thresholdDb = parameters.sensitivityDb});
    const auto &activity = freeze.atTick(tick.activity, position);
    cutBank.updateTargets(tick, parameters, activity, position == 0 ? 0 : controlPeriod);
    monitor.updateControl(range, keyChannels);
    samplesUntilControl = controlPeriod;
    return &tick;
}

void SpaceItEngine::writeAnalysisTick(AnalysisFrame &tick, std::size_t channels, bool hostBypassed,
                                      AnalysisTransport *editor,
                                      AnalysisTransport::Request &request) noexcept SPACEIT_DSP_NONBLOCKING
{
    monitor.writeFrame(tick, hostBypassed);
    cutBank.writeFrame(tick);
    tick.mainChannels = channels;
    tick.displayMidSide = channels == 2 && parameters.midSide;
    tick.freezeStatus = freeze.status();
    if (request.generation == 0)
        return;
    if (editor->currentRequest().generation != request.generation)
    {
        // Stop optional work at the next tick after the reader changes.
        request = {};
        return;
    }
    if (position < nextEditorSample)
        return;
    EditorAnalysisFrame frame{.analysis = tick,
                              .sampleRate = sampleRate,
                              .mainAvailable = request.includeMain,
                              .selfKey = parameters.selfKey};
    if (request.includeMain)
        frame.mainLevelDb =
            displayMain.sampleFrame(position, {.range = {}, .thresholdDb = detectorFloorDb}).levelDb;
    (void)editor->publish(editorGeneration, frame);
    nextEditorSample = position + editorPeriod;
}

SpaceItEngine::RenderedSample SpaceItEngine::renderSample(
    const SampleFrame &sample, bool displayMainEnabled) noexcept SPACEIT_DSP_NONBLOCKING
{
    if (displayMainEnabled)
        displayMain.processSample(sample.dry, sample.mainChannels, false);
    const auto detected = detectionSlope.process(sample.key, sample.keyChannels, parameters.selfKey);
    detector.processSample(detected, sample.keyChannels, parameters.selfKey);
    monitor.setPluginBypassed(parameters.bypass);

    auto *tick = updateDetectorControl(sample.keyChannels);
    const auto fraction =
        static_cast<double>(controlPeriod - samplesUntilControl + 1) / static_cast<double>(controlPeriod);
    auto wet = cutBank.render(sample.dry, fraction);
    if (!sample.validLeft)
        wet.left = 0.0;
    if (!sample.validRight)
        wet.right = 0.0;
    return {monitor.process({.dry = sample.dry, .wet = wet, .key = sample.key},
                            {.main = sample.mainChannels, .key = sample.keyChannels}, sample.hostBypassed),
            tick};
}

template <AudioSample Sample>
void SpaceItEngine::processSample(const ProcessContext<Sample> &context, std::size_t offset,
                                  AnalysisTransport *editor,
                                  AnalysisTransport::Request &request) noexcept SPACEIT_DSP_NONBLOCKING
{
    // Read the requested key and both dry lanes before any writes to aliased storage.
    const auto channels = context.mainInput.size();
    const auto rawLeft = context.mainInput[0][offset];
    const auto rawRight = channels == 2 ? context.mainInput[1][offset] : Sample{};
    const auto validLeft = validSample(rawLeft);
    const auto validRight = validSample(rawRight);
    const auto left = validLeft ? rawLeft : Sample{};
    const auto right = validRight ? rawRight : Sample{};
    auto outputLeft = left;
    auto outputRight = right;
    const auto key = context.keyInput;
    if (prepared)
    {
        const StereoSamples dry{left, right};
        const auto selected = parameters.selfKey ? dry : readKey(key, offset);
        const auto [audible, tick] = renderSample({.dry = dry,
                                                   .key = selected,
                                                   .mainChannels = channels,
                                                   .keyChannels = parameters.selfKey ? channels : key.size(),
                                                   .validLeft = validLeft,
                                                   .validRight = validRight,
                                                   .hostBypassed = context.hostBypassed},
                                                  request.includeMain);
        // Keep typed dry bits, including float subnormals under the host's denormal mode.
        outputLeft = audible.left == dry.left ? left : static_cast<Sample>(audible.left);
        outputRight = audible.right == dry.right ? right : static_cast<Sample>(audible.right);
        if (tick != nullptr)
            writeAnalysisTick(*tick, channels, context.hostBypassed, editor, request);
        --samplesUntilControl;
        ++position;
    }
    context.mainOutput[0][offset] = outputLeft;
    if (channels == 2)
        context.mainOutput[1][offset] = outputRight;
}

template <AudioSample Sample>
void SpaceItEngine::process(const ProcessContext<Sample> &context, std::span<const ParameterEvent> events,
                            AnalysisTransport *editor) noexcept SPACEIT_DSP_NONBLOCKING
{
    if (!validContext(context))
        return;

    // Reject a malformed event batch as a whole, with no sorting or allocation.
    if (prepared && !validEvents(events, context.sampleCount))
        events = {};
    if (prepared)
        cutBank.trackChannels(context.mainInput.size());

    auto editorRequest = beginEditorBlock(editor);

    std::size_t nextEvent = 0;
    for (std::size_t i = 0; i < context.sampleCount; ++i)
    {
        if (prepared)
            applyEventsAt(events, nextEvent, i);
        processSample(context, i, editor, editorRequest);
    }
}

template void SpaceItEngine::process(const ProcessContext<float> &, std::span<const ParameterEvent>,
                                     AnalysisTransport *) noexcept SPACEIT_DSP_NONBLOCKING;
template void SpaceItEngine::process(const ProcessContext<double> &, std::span<const ParameterEvent>,
                                     AnalysisTransport *) noexcept SPACEIT_DSP_NONBLOCKING;
} // namespace spaceit::dsp
