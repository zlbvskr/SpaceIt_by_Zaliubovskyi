// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (c) 2026 Roman Zaliubovskyi

#include "AnalysisGraphDrawing.h"

namespace spaceit::ui
{
using namespace analysis_detail;

void AnalysisGraph::placeLabels()
{
    const auto insetX = 0.02f * window.getWidth();
    const auto insetY = 0.018f * window.getHeight() + 1.5f;
    title = makeSmallTextPath(isOutput ? "MAIN" : "KEY", 11.5f, 0.17f);
    title.applyTransform(juce::AffineTransform::translation(window.getX() + insetX - title.getBounds().getX(),
                                                            window.getY() + insetY - title.getBounds().getY()));
    noKeyLabel = makeSmallTextPath("NO KEY", 13.5f, 0.20f);
    placeLettering(noKeyLabel, window.getCentre());

    frozenLabel = makeSmallTextPath("FROZEN", 10.5f, 0.17f);
    frozenLabel.applyTransform(
        juce::AffineTransform::translation(window.getCentreX() - frozenLabel.getBounds().getCentreX(),
                                           window.getY() + insetY - frozenLabel.getBounds().getY()));

    deltaLabel = makeSmallTextPath("DELTA", 10.5f, 0.17f);
    deltaLabel.applyTransform(
        juce::AffineTransform::translation(window.getCentreX() - deltaLabel.getBounds().getCentreX(),
                                           window.getY() + insetY - deltaLabel.getBounds().getY()));

    auditionLabel = makeSmallTextPath("AUDITION", 10.5f, 0.17f);
    auditionLabel.applyTransform(
        juce::AffineTransform::translation(window.getCentreX() - auditionLabel.getBounds().getCentreX(),
                                           window.getY() + insetY - auditionLabel.getBounds().getY()));

    heldLabel = makeSmallTextPath("NORMAL OUTPUT HELD", 8.8f);
    const auto heldBounds = heldLabel.getBounds();
    heldBadgeRect = {window.getCentreX() - (heldBounds.getWidth() + 12.0f) * 0.5f,
                     plotBounds().getBottom() - 23.0f, heldBounds.getWidth() + 12.0f, 14.5f};
    placeLettering(heldLabel, heldBadgeRect.getCentre());

    stereoLrLabel = makeSmallTextPath("L/R", 10.2f, 0.14f);
    stereoLrLabel.applyTransform(juce::AffineTransform::translation(
        title.getBounds().getRight() + 9.0f - stereoLrLabel.getBounds().getX(),
        window.getY() + insetY - stereoLrLabel.getBounds().getY()));

    stereoMsLabel = makeSmallTextPath("M/S", 10.2f, 0.14f);
    stereoMsLabel.applyTransform(juce::AffineTransform::translation(
        title.getBounds().getRight() + 9.0f - stereoMsLabel.getBounds().getX(),
        window.getY() + insetY - stereoMsLabel.getBounds().getY()));

    unitsLabel = makeSmallTextPath(isOutput ? "dBFS  /  CUT dB" : "dBFS", 10.8f, 0.16f);
    unitsLabel.applyTransform(
        juce::AffineTransform::translation(window.getRight() - insetX - unitsLabel.getBounds().getRight(),
                                           window.getY() + insetY - unitsLabel.getBounds().getY()));
}

void AnalysisGraph::rebuildFilterVisuals()
{
    const auto plot = plotBounds();
    if (plot.isEmpty())
        return;

    const float lowX = xForFrequency(lowCutHz);
    const float highX = xForFrequency(highCutHz);

    juce::Path rawLowHatch, rawHighHatch;
    populateHatching(rawLowHatch, lowCutHz > 20.05 ? juce::Rectangle<float>{plot.getX(), plot.getY(),
                                                                            std::max(0.0f, lowX - plot.getX()),
                                                                            plot.getHeight()}
                                                   : juce::Rectangle<float>{});
    populateHatching(rawHighHatch,
                     highCutHz < 19950.0
                         ? juce::Rectangle<float>{highX, plot.getY(), std::max(0.0f, plot.getRight() - highX),
                                                  plot.getHeight()}
                         : juce::Rectangle<float>{});
    lowHatchPath.clear();
    highHatchPath.clear();
    if (!rawLowHatch.isEmpty())
        juce::PathStrokeType{0.6f}.createStrokedPath(lowHatchPath, rawLowHatch);
    if (!rawHighHatch.isEmpty())
        juce::PathStrokeType{0.6f}.createStrokedPath(highHatchPath, rawHighHatch);

    auto makeTab = [&](juce::Path &p, juce::Path &s, float cx) {
        p.clear();
        s.clear();
        const float clampedCx = std::clamp(cx, plot.getX() + 3.5f, plot.getRight() - 3.5f);
        const float baseY = plot.getBottom() + 0.5f;
        const float topY = baseY - 6.5f;
        p.startNewSubPath(clampedCx - 4.0f, baseY);
        p.lineTo(clampedCx - 3.2f, topY + 2.0f);
        p.lineTo(clampedCx, topY);
        p.lineTo(clampedCx + 3.2f, topY + 2.0f);
        p.lineTo(clampedCx + 4.0f, baseY);
        p.closeSubPath();
        juce::PathStrokeType{0.75f}.createStrokedPath(s, p);
    };
    makeTab(lowHandlePath, lowHandleStroke, lowX);
    makeTab(highHandlePath, highHandleStroke, highX);
    rebuildSlopeCurve(plot);
}

void AnalysisGraph::rebuildSlopeCurve(const juce::Rectangle<float> &plot)
{
    constexpr std::size_t samples = 193;
    juce::Path rawSlope;
    rawSlope.preallocateSpace(static_cast<int>(samples * 3));
    for (std::size_t i = 0; i < samples; ++i)
    {
        const double normX = static_cast<double>(i) / static_cast<double>(samples - 1);
        const double hz = SpectrumAnalyzer::frequencyForNormalizedX(normX);
        const double db = SpectrumAnalyzer::detectionSlopeDb({.sampleRate = currentRateHz,
                                                              .frequencyHz = hz,
                                                              .low = {lowCutHz, lowSlopeDbOct},
                                                              .high = {highCutHz, highSlopeDbOct}});
        const float px = plot.getX() + static_cast<float>(normX) * plot.getWidth();
        const float py = yForDb(db);
        if (i == 0)
            rawSlope.startNewSubPath(px, py);
        else
            rawSlope.lineTo(px, py);
    }
    slopeCurvePath.clear();
    juce::PathStrokeType{1.15f}.createStrokedPath(slopeCurvePath, rawSlope);
}

void AnalysisGraph::updateChip()
{
    const Handle h = activeHandle != Handle::none ? activeHandle : hoveredHandle;
    if (h == Handle::none || isOutput)
    {
        chipVisible = false;
        chipText.clear();
        chipTextPath.clear();
        return;
    }

    const bool isHigh = (h == Handle::high);
    const double hz = isHigh ? highCutHz : lowCutHz;
    const auto formatted = NumberFormatter::formatFrequencyHz(hz);
    chipText = (isHigh ? juce::String("HIGH CUT ") : juce::String("LOW CUT ")) + formatted;
    chipTextPath = makeSmallTextPath(chipText, 9.5f, 0.05f);
    const auto plot = plotBounds();
    const auto tb = chipTextPath.getBounds();
    const float w = tb.getWidth() + 12.0f;
    const float hBox = 16.0f;
    const float hx = xForFrequency(hz);
    const float cx =
        std::clamp(isHigh ? hx - w - 6.0f : hx + 6.0f, plot.getX() + 4.0f, plot.getRight() - w - 4.0f);
    const float cy = plot.getBottom() - hBox - 10.0f;
    chipRect = {cx, cy, w, hBox};
    placeLettering(chipTextPath, chipRect.getCentre());
    chipVisible = true;
}

float AnalysisGraph::xForFrequency(double hz) const noexcept
{
    const auto plot = plotBounds();
    return plot.getX() + static_cast<float>(SpectrumAnalyzer::normalizedXForFrequency(hz)) * plot.getWidth();
}

double AnalysisGraph::frequencyForX(float x) const noexcept
{
    const auto plot = plotBounds();
    if (plot.getWidth() <= 0.0f)
        return 20.0;
    const double t =
        std::clamp(static_cast<double>(x - plot.getX()) / static_cast<double>(plot.getWidth()), 0.0, 1.0);
    return SpectrumAnalyzer::frequencyForNormalizedX(t);
}

float AnalysisGraph::yForDb(double db) const noexcept
{
    const auto plot = plotBounds();
    return plot.getY() + static_cast<float>(SpectrumAnalyzer::normalizedYForDb(db)) * plot.getHeight();
}

} // namespace spaceit::ui
