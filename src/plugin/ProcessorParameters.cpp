// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (c) 2026 Roman Zaliubovskyi

#include "SpaceItProcessor.h"
#include <cmath>
#include <memory>

namespace spaceit::plugin
{
namespace
{
constexpr auto spaceId = "space";
constexpr auto sourceId = "keySource";
constexpr auto lowId = "rangeLowHz";
constexpr auto highId = "rangeHighHz";
constexpr auto attackId = "attackMs";
constexpr auto releaseId = "releaseMs";
constexpr auto thresholdId = "sensitivityDb";
constexpr auto ceilingId = "maxCutDb";
constexpr auto bypassId = "bypass";
constexpr auto stereoId = "stereoMode";
constexpr auto focusId = "focus";
constexpr auto lowCutSlopeId = "LOWCUT_SLOPE";
constexpr auto highCutSlopeId = "HIGHCUT_SLOPE";

dsp::DetectionSlope readSlope(float choice) noexcept
{
    if (choice == 2.0f)
        return dsp::DetectionSlope::db48;
    if (choice == 1.0f)
        return dsp::DetectionSlope::db24;
    return dsp::DetectionSlope::db12;
}

juce::AudioProcessorValueTreeState::ParameterLayout parameterLayout()
{
    using Range = juce::NormalisableRange<float>;
    constexpr dsp::ParameterSnapshot defaults{};
    constexpr auto version = 1;
    const Range frequency{
        20.0f, 20000.0f,
        [](float low, float high, float proportion) { return low * std::pow(high / low, proportion); },
        [](float low, float high, float hz) { return std::log(hz / low) / std::log(high / low); }};
    Range attack{0.5f, 60.0f};
    Range release{20.0f, 600.0f};
    attack.setSkewForCentre(static_cast<float>(defaults.attackMs));
    release.setSkewForCentre(static_cast<float>(defaults.releaseMs));

    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    auto addFloat = [&](const char *id, const char *label, const Range &range, double initial,
                        const char *unit) {
        layout.add(std::make_unique<juce::AudioParameterFloat>(
            juce::ParameterID{id, version}, label, range, static_cast<float>(initial),
            juce::AudioParameterFloatAttributes{}.withLabel(unit)));
    };
    addFloat(spaceId, "SPACE", {0.0f, 100.0f, 0.1f}, defaults.spacePercent, "%");
    layout.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID{sourceId, version}, "Key Source",
                                                            juce::StringArray{"External", "Self"}, 0));
    addFloat(lowId, "Key Range Low", frequency, defaults.rangeLowHz, "Hz");
    addFloat(highId, "Key Range High", frequency, defaults.rangeHighHz, "Hz");
    addFloat(attackId, "Attack", attack, defaults.attackMs, "ms");
    addFloat(releaseId, "Release", release, defaults.releaseMs, "ms");
    addFloat(thresholdId, "Sensitivity Threshold", {-72.0f, -12.0f}, defaults.sensitivityDb, "dBFS");
    addFloat(ceilingId, "Max Cut", {1.0f, 18.0f}, defaults.maxCutDb, "dB");
    layout.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{bypassId, version}, "Bypass",
                                                          defaults.bypass));
    layout.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID{stereoId, version}, "Stereo Mode",
                                                            juce::StringArray{"L/R", "M/S"}, 0));
    addFloat(focusId, "Focus", {-100.0f, 100.0f}, defaults.focus, "");
    const juce::StringArray slopeChoices{"12 dB/oct", "24 dB/oct", "48 dB/oct"};
    layout.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID{lowCutSlopeId, version},
                                                            "Low Cut Slope", slopeChoices,
                                                            static_cast<int>(defaults.lowCutSlope)));
    layout.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID{highCutSlopeId, version},
                                                            "High Cut Slope", slopeChoices,
                                                            static_cast<int>(defaults.highCutSlope)));
    return layout;
}
} // namespace

SpaceItProcessor::SpaceItProcessor()
    : AudioProcessor(BusesProperties()
                         .withInput("Input", juce::AudioChannelSet::stereo(), true)
                         .withOutput("Output", juce::AudioChannelSet::stereo(), true)
                         .withInput("Sidechain", juce::AudioChannelSet::stereo(), false)),
      parameters(*this, nullptr, "SpaceItParameters", parameterLayout()),
      raw{parameters.getRawParameterValue(spaceId),       parameters.getRawParameterValue(sourceId),
          parameters.getRawParameterValue(lowId),         parameters.getRawParameterValue(highId),
          parameters.getRawParameterValue(attackId),      parameters.getRawParameterValue(releaseId),
          parameters.getRawParameterValue(thresholdId),   parameters.getRawParameterValue(ceilingId),
          parameters.getRawParameterValue(bypassId),      parameters.getRawParameterValue(stereoId),
          parameters.getRawParameterValue(focusId),       parameters.getRawParameterValue(lowCutSlopeId),
          parameters.getRawParameterValue(highCutSlopeId)},
      bypassParameter(parameters.getParameter(bypassId))
{
    static_assert(std::atomic<float>::is_always_lock_free);
    static_assert(std::atomic<std::uint64_t>::is_always_lock_free);
    setLatencySamples(dsp::SpaceItEngine::latencySamples());
}

dsp::ParameterSnapshot SpaceItProcessor::loadParameters() const noexcept
{
    // Match APVTS's sequentially consistent raw stores. A restore that changes any
    // of these values cannot slip between two observations of the same revision.
    return {.spacePercent = raw.space->load(),
            .rangeLowHz = raw.rangeLow->load(),
            .rangeHighHz = raw.rangeHigh->load(),
            .attackMs = raw.attack->load(),
            .releaseMs = raw.release->load(),
            .sensitivityDb = raw.threshold->load(),
            .maxCutDb = raw.ceiling->load(),
            .focus = raw.focus->load(),
            .bypass = raw.bypass->load() >= 0.5f,
            .selfKey = raw.source->load() >= 0.5f,
            .midSide = raw.stereo->load() >= 0.5f,
            .lowCutSlope = readSlope(raw.lowCutSlope->load()),
            .highCutSlope = readSlope(raw.highCutSlope->load())};
}

void SpaceItProcessor::applyRestoredParameters(const dsp::ParameterSnapshot &values)
{
    auto apply = [&](const char *id, double value) {
        auto *parameter = parameters.getParameter(id);
        const auto normalized = parameter->convertTo0to1(static_cast<float>(value));
        if (parameter->getValue() != normalized)
            parameter->setValueNotifyingHost(normalized);
    };
    apply(spaceId, values.spacePercent);
    apply(sourceId, values.selfKey);
    apply(lowId, values.rangeLowHz);
    apply(highId, values.rangeHighHz);
    apply(attackId, values.attackMs);
    apply(releaseId, values.releaseMs);
    apply(thresholdId, values.sensitivityDb);
    apply(ceilingId, values.maxCutDb);
    apply(bypassId, values.bypass);
    apply(stereoId, values.midSide);
    apply(focusId, values.focus);
    apply(lowCutSlopeId, static_cast<int>(values.lowCutSlope));
    apply(highCutSlopeId, static_cast<int>(values.highCutSlope));
}
} // namespace spaceit::plugin
