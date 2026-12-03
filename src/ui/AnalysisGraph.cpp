// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (c) 2026 Roman Zaliubovskyi

#include "AnalysisGraphAnalyzers.h"
#include "AnalysisGraphDrawing.h"

namespace spaceit::ui
{
using namespace analysis_detail;

namespace
{
struct SpectrumUpdate
{
    SpectrumAnalyzer &analyzer;
    SpectrumAnalyzer::CurveDb &smoothed;
    bool &available;
};

bool pushSpectrum(SpectrumUpdate update, SpectrumAnalyzer::Lanes lanes,
                  const AnalysisGraph::AudioBlock &block) noexcept
{
    if (lanes.left == nullptr || update.analyzer.pushSamples(lanes, block.sampleCount, block.stereo) == 0)
        return false;

    const auto &measured = update.analyzer.currentCurveDb();
    constexpr double smoothAlpha = 0.68;
    if (!update.available)
        update.smoothed = measured;
    else
        for (std::size_t i = 0; i < measured.size(); ++i)
            update.smoothed[i] = std::lerp(update.smoothed[i], measured[i], smoothAlpha);
    update.available = true;
    return true;
}
} // namespace

class AnalysisGraph::Accessibility final : public juce::AccessibilityHandler
{
  public:
    explicit Accessibility(AnalysisGraph &graph)
        : juce::AccessibilityHandler(graph, juce::AccessibilityRole::image), owner(graph)
    {
    }

    juce::String getTitle() const override { return owner.getName(); }
    juce::String getHelp() const override
    {
        return owner.isOutput ? "Measured main post-cut FFT spectrum in dBFS, pre-cut ghost, and applied "
                                "dynamic EQ cut in dB."
                              : "Sidechain key 4096-pt FFT spectrum in dBFS with draggable HP/LP cutoffs and "
                                "detection slope in dB.";
    }
    juce::String getDescription() const override
    {
        if (owner.frozen)
            return "Frozen";
        if (owner.auditioning)
            return "Auditioning key";
        if (owner.holding)
            return "Normal output held during audition";
        if (!owner.isOutput && !owner.keyActive)
            return "No key signal";
        if (owner.isOutput)
            return "Peak reduction " + juce::String(NumberFormatter::formatDb(-owner.peakCutDb));
        return "Key signal active";
    }

  private:
    AnalysisGraph &owner;
};

juce::Path AnalysisGraph::makeSmallTextPath(const juce::String &text, float fontSize, float tracking) const
{
    return cache.engraving().letteringPath(text, fontSize, tracking);
}

AnalysisGraph::AnalysisGraph(const skin::AssetCache &assets, bool output)
    : analyzers(std::make_unique<Analyzers>()), cache(assets), isOutput(output)
{
    setComponentID(isOutput ? "analysisGraph" : "keyGraph");
    setName(isOutput ? "MAIN output and attenuation" : "KEY sidechain spectrum");
    setTitle(getName());
    setAccessible(true);
    setInterceptsMouseClicks(!output, false);

    frontSkirt.preallocateSpace(1024);
    frontGlowOuter.preallocateSpace(1024);
    frontGlowInner.preallocateSpace(1024);
    frontStroke.preallocateSpace(1024);
    frontActiveSrc.preallocateSpace(1024);
    frontOuterHaloSrc.preallocateSpace(256);
    ghost.preallocateSpace(1024);
    slopeCurvePath.preallocateSpace(1024);
    lowHatchPath.preallocateSpace(512);
    highHatchPath.preallocateSpace(512);
    lowHandlePath.preallocateSpace(32);
    highHandlePath.preallocateSpace(32);
    lowHandleStroke.preallocateSpace(128);
    highHandleStroke.preallocateSpace(128);
    curtainStroke.preallocateSpace(1024);
    chipTextPath.preallocateSpace(512);
    peakTextPath.preallocateSpace(512);
    for (auto &shade : curtain)
        shade.preallocateSpace(512);

    response.prepare(48000.0);
    clear();
}

AnalysisGraph::~AnalysisGraph() = default;

std::unique_ptr<juce::AccessibilityHandler> AnalysisGraph::createAccessibilityHandler()
{
    return std::make_unique<Accessibility>(*this);
}

void AnalysisGraph::setFilterParameters(const FilterParameters &filters)
{
    lowCutParam = filters.lowCut;
    highCutParam = filters.highCut;
    lowSlopeParam = filters.lowSlope;
    highSlopeParam = filters.highSlope;
    syncFilterParameters();
}

void AnalysisGraph::syncFilterParameters()
{
    const double nextLow = lowCutParam != nullptr
                               ? static_cast<double>(lowCutParam->convertFrom0to1(lowCutParam->getValue()))
                               : 20.0;
    const double nextHigh = highCutParam != nullptr
                                ? static_cast<double>(highCutParam->convertFrom0to1(highCutParam->getValue()))
                                : 20000.0;
    const int nextLowSlope = readSlopeChoice(lowSlopeParam);
    const int nextHighSlope = readSlopeChoice(highSlopeParam);

    if (std::abs(nextLow - lowCutHz) > 0.001 || std::abs(nextHigh - highCutHz) > 0.001 ||
        nextLowSlope != lowSlopeDbOct || nextHighSlope != highSlopeDbOct)
    {
        lowCutHz = std::clamp(nextLow, 20.0, 20000.0);
        highCutHz = std::clamp(nextHigh, 20.0, 20000.0);
        lowSlopeDbOct = nextLowSlope;
        highSlopeDbOct = nextHighSlope;
        rebuildFilterVisuals();
        if (chipVisible)
            updateChip();
        repaint();
    }
}

void AnalysisGraph::clear()
{
    cursor = lineCount = 0;
    lastHistoryPush = -1.0;
    time = 0.0;
    peakCutDb = 0.0;
    peakCutHz = 1000.0;
    peakCutText.clear();
    peakTextPath.clear();
    frontSkirt.clear();
    frontGlowOuter.clear();
    frontGlowInner.clear();
    frontStroke.clear();
    ghost.clear();
    for (auto &fill : curtain)
        fill.clear();
    curtainStroke.clear();
    frozen = holding = keyActive = haveGhost = false;
    bypassed = auditioning = deltaActive = midSide = false;
    pendingPrimaryHop = havePrimarySpectrum = haveGhostSpectrum = false;
    waterfallDirty = true;
    wfLastRenderTime = -1.0;
    if (waterfallCache.isValid())
        waterfallCache.clear(waterfallCache.getBounds(), juce::Colour{});
    if (analyzers != nullptr)
        analyzers->reset();
    repaint();
}

void AnalysisGraph::pushAudioSamples(const AudioBlock &block, bool forceCommit)
{
    if (block.sampleCount == 0 || analyzers == nullptr)
        return;

    if (block.sampleRateHz >= 8000.0 && std::abs(block.sampleRateHz - currentRateHz) > 1.0)
    {
        currentRateHz = block.sampleRateHz;
        analyzers->prepare(currentRateHz);
        response.prepare(currentRateHz);
        rebuildFilterVisuals();
    }
    if (frozen || holding)
        return;

    if (pushSpectrum({analyzers->primary, analyzers->primarySmooth, havePrimarySpectrum}, block.primary, block))
        pendingPrimaryHop = true;
    if (isOutput && !deltaActive && !bypassed &&
        pushSpectrum({analyzers->secondary, analyzers->secondarySmooth, haveGhostSpectrum}, block.dry, block))
        rebuildGhostPath();

    if (forceCommit && havePrimarySpectrum)
    {
        buildRibbonFromCurve(analyzers->primarySmooth, time, reduced);
        pendingPrimaryHop = false;
    }
}

void AnalysisGraph::updateDisplayModes(const dsp::AnalysisFrame &frame)
{
    const bool prevBypassed = bypassed;
    const bool prevFrozen = frozen;
    const bool prevHolding = holding;
    const bool prevKeyActive = keyActive;

    bypassed = frame.normalWetWeight == 0.0 && frame.listenWeight == 0.0 && frame.deltaWeight == 0.0;
    frozen = frame.freezeStatus == dsp::FreezeStatus::captured;
    keyActive = frame.keyStatus == dsp::KeyStatus::active;
    auditioning = frame.monitorMode == dsp::MonitorMode::listenSC || frame.listenWeight > 0.0;
    deltaActive = frame.monitorMode == dsp::MonitorMode::delta || frame.deltaWeight > 0.0;
    holding = isOutput && auditioning;
    midSide = frame.displayMidSide;
    haveGhost = isOutput && haveGhostSpectrum && !deltaActive && !bypassed;
    if (prevBypassed != bypassed || prevFrozen != frozen || prevHolding != holding ||
        prevKeyActive != keyActive)
        waterfallDirty = true;
}

void AnalysisGraph::updateAttenuation(const dsp::AnalysisFrame &frame)
{
    if (!isOutput)
        return;
    if (deltaActive)
    {
        for (auto &shade : curtain)
            shade.clear();
        peakCutDb = 0.0;
        peakCutText.clear();
        peakTextPath.clear();
    }
    else if (!holding)
        makeCurtain(response.evaluate(frame));
}

void AnalysisGraph::pushHistoryIfDue()
{
    if (frozen || holding)
        return;

    // Phase-lock the waterfall history to 30 Hz even when the timer varies.
    const auto elapsed = time - lastHistoryPush;
    const auto due = lastHistoryPush < 0.0 || elapsed >= historyCadenceSeconds - 1e-4;
    if (bypassed)
    {
        pendingPrimaryHop = false;
        if (lineCount == 0 || !due)
            return;
        for (auto &level : analyzers->primarySmooth)
            level = std::lerp(level, SpectrumAnalyzer::floorDb, 0.35);
    }
    else if (!due || !pendingPrimaryHop || !havePrimarySpectrum || (!isOutput && !keyActive))
        return;

    buildRibbonFromCurve(analyzers->primarySmooth, time, reduced);
    pendingPrimaryHop = false;
    lastHistoryPush = lastHistoryPush < 0.0 || elapsed > 2.0 * historyCadenceSeconds
                          ? time
                          : lastHistoryPush + historyCadenceSeconds;
}

void AnalysisGraph::setFrame(const dsp::EditorAnalysisFrame &frame, double seconds, bool reducedMotion)
{
    time = seconds;
    reduced = reducedMotion;
    updateDisplayModes(frame.analysis);
    const auto rate =
        frame.sampleRate >= 8000.0 && frame.sampleRate <= 384000.0 ? frame.sampleRate : currentRateHz;
    if (std::abs(rate - currentRateHz) > 1.0)
    {
        currentRateHz = rate;
        response.prepare(rate);
        if (analyzers != nullptr)
            analyzers->prepare(rate);
        rebuildFilterVisuals();
    }

    updateAttenuation(frame.analysis);
    pushHistoryIfDue();
    if (reducedMotion && lineCount > 1)
        lineCount = 1;
    repaint();
}

void AnalysisGraph::updateTime(double seconds)
{
    time = seconds;
    if (lineCount > 1 && !frozen && !holding &&
        (wfLastRenderTime < 0.0 || std::abs(seconds - wfLastRenderTime) >= 0.032))
        waterfallDirty = true;
    repaint();
}

} // namespace spaceit::ui
