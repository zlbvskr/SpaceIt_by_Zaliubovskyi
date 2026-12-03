// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (c) 2026 Roman Zaliubovskyi

#include "AnalysisGraphAnalyzers.h"
#include "AnalysisGraphDrawing.h"

namespace spaceit::ui
{
using namespace analysis_detail;

struct AnalysisGraph::RibbonSpline
{
    static constexpr auto count = SpectrumAnalyzer::nodeCount;
    std::array<double, count> normY{};
    std::array<double, count> slopeNorm{};
    std::array<double, count> xs{};
    std::array<double, count> ys{};
    std::array<double, count> slopesPx{};

    RibbonSpline(const SpectrumAnalyzer::CurveDb &curve, const SpectrumAnalyzer &analyzer,
                 const juce::Rectangle<float> &plot) noexcept
    {
        const auto &freqs = analyzer.nodeFrequenciesHz();
        std::array<double, count> normX{};
        for (std::size_t i = 0; i < count; ++i)
        {
            normX[i] = SpectrumAnalyzer::normalizedXForFrequency(freqs[i]);
            normY[i] = SpectrumAnalyzer::normalizedYForDb(curve[i]);
            xs[i] = static_cast<double>(plot.getX()) + normX[i] * static_cast<double>(plot.getWidth());
            ys[i] = static_cast<double>(plot.getY()) + normY[i] * static_cast<double>(plot.getHeight());
        }
        SpectrumAnalyzer::computePchipSlopes({.x = normX, .y = normY}, slopeNorm);
        const double scaleRatio =
            static_cast<double>(plot.getHeight()) / std::max(1.0, static_cast<double>(plot.getWidth()));
        for (std::size_t i = 0; i < count; ++i)
            slopesPx[i] = slopeNorm[i] * scaleRatio;
    }
};

void AnalysisGraph::sampleRibbon(Ribbon &ribbon, const RibbonSpline &spline) noexcept
{
    // Cache 320 Hermite spline samples for linear interpolation during waterfall rasterization.
    constexpr auto count = RibbonSpline::count;
    constexpr double nodeStepX = 1.0 / static_cast<double>(count - 1);
    const auto &normY = spline.normY;
    const auto &slopeNorm = spline.slopeNorm;
    float minNy = 1.0f, maxNy = 0.0f;
    for (std::size_t k = 0; k < Ribbon::lutSize; ++k)
    {
        const double t = static_cast<double>(k) / static_cast<double>(Ribbon::lutSize - 1);
        const double fIdx = t * static_cast<double>(count - 1);
        const auto i0 = std::min(static_cast<std::size_t>(fIdx), count - 2);
        const double u = fIdx - static_cast<double>(i0);
        const double oo = (1.0 - u) * (1.0 - u);
        const double uu = u * u;
        const double ny = (1.0 + 2.0 * u) * oo * normY[i0] + u * oo * nodeStepX * slopeNorm[i0] +
                          uu * (3.0 - 2.0 * u) * normY[i0 + 1] + uu * (u - 1.0) * nodeStepX * slopeNorm[i0 + 1];
        const float clampedNy = static_cast<float>(std::clamp(ny, 0.0, 1.0));
        ribbon.pchipLutY[k] = clampedNy;
        minNy = std::min(minNy, clampedNy);
        maxNy = std::max(maxNy, clampedNy);
    }
    ribbon.minNormY = minNy;
    ribbon.maxNormY = maxNy;
}

void AnalysisGraph::buildRibbonSkirt(const RibbonSpline &spline, const juce::Rectangle<float> &plot)
{
    const auto &xs = spline.xs;
    const auto &ys = spline.ys;
    frontSkirt.clear();
    frontSkirt.startNewSubPath(static_cast<float>(xs[0]), static_cast<float>(ys[0]));
    for (std::size_t i = 1; i < RibbonSpline::count; ++i)
        frontSkirt.lineTo(static_cast<float>(xs[i]), static_cast<float>(ys[i]));
    frontSkirt.lineTo(plot.getRight(), plot.getBottom());
    frontSkirt.lineTo(plot.getX(), plot.getBottom());
    frontSkirt.closeSubPath();
}

void AnalysisGraph::buildRibbonStrokes(const RibbonSpline &spline, const SpectrumAnalyzer::CurveDb &curve,
                                       const juce::Rectangle<float> &plot)
{
    const auto &xs = spline.xs;
    const auto &ys = spline.ys;
    constexpr auto count = RibbonSpline::count;
    frontActiveSrc.clear();
    frontOuterHaloSrc.clear();
    // Skip silent segments so the glow has no bright baseline.
    constexpr double activeThresholdDb = -89.4;
    std::size_t i = 0;
    while (i + 1 < count)
    {
        if (curve[i] <= activeThresholdDb && curve[i + 1] <= activeThresholdDb)
        {
            ++i;
            continue;
        }
        const std::size_t segStart = i;
        while (i + 1 < count && (curve[i] > activeThresholdDb || curve[i + 1] > activeThresholdDb))
            ++i;
        appendPchipCurve(frontActiveSrc, xs.data(), ys.data(), spline.slopesPx.data(), segStart, i, plot, true);
        frontOuterHaloSrc.startNewSubPath(static_cast<float>(xs[segStart]), static_cast<float>(ys[segStart]));
        for (std::size_t j = segStart + 2; j < i; j += 2)
            frontOuterHaloSrc.lineTo(static_cast<float>(xs[j]), static_cast<float>(ys[j]));
        frontOuterHaloSrc.lineTo(static_cast<float>(xs[i]), static_cast<float>(ys[i]));
    }

    frontGlowOuter.clear();
    frontGlowInner.clear();
    frontStroke.clear();
    if (frontActiveSrc.isEmpty())
        return;
    juce::PathStrokeType{4.2f, juce::PathStrokeType::beveled, juce::PathStrokeType::rounded}.createStrokedPath(
        frontGlowOuter, frontOuterHaloSrc);
    juce::PathStrokeType{2.1f, juce::PathStrokeType::beveled, juce::PathStrokeType::rounded}.createStrokedPath(
        frontGlowInner, frontActiveSrc);
    juce::PathStrokeType{1.5f, juce::PathStrokeType::beveled, juce::PathStrokeType::rounded}.createStrokedPath(
        frontStroke, frontActiveSrc);
}

void AnalysisGraph::buildRibbonFromCurve(const SpectrumAnalyzer::CurveDb &curve, double seconds,
                                         bool reducedMotion)
{
    if (window.isEmpty())
        return;
    const auto plot = plotBounds();
    auto &ribbon = history[cursor];
    const RibbonSpline spline(curve, analyzers->primary, plot);
    sampleRibbon(ribbon, spline);
    buildRibbonSkirt(spline, plot);
    buildRibbonStrokes(spline, curve, plot);
    ribbon.arrival = seconds;
    cursor = (cursor + 1) % historySize;
    lineCount = std::min(lineCount + 1, reducedMotion ? std::size_t{1} : historySize);
    waterfallDirty = true;
}

void AnalysisGraph::rebuildGhostPath()
{
    if (window.isEmpty() || analyzers == nullptr)
        return;
    const auto raw = makeSpectrumPath(analyzers->secondarySmooth, analyzers->secondary, plotBounds());
    ghost.clear();
    juce::PathStrokeType{1.0f}.createStrokedPath(ghost, raw);
    haveGhost = isOutput && !deltaActive && !bypassed;
}

juce::AffineTransform AnalysisGraph::ribbonTransform(std::size_t age) const noexcept
{
    if (age == 0 || historySize <= 1)
        return {};
    const float depth = static_cast<float>(age) / static_cast<float>(historySize - 1);
    const auto plot = plotBounds();
    // Subtle perspective compression & upward horizon receding for Monitor C waterfall.
    const float sx = 1.0f - 0.042f * depth;
    const float sy = 1.0f - 0.055f * depth;
    const float pivotX = plot.getCentreX();
    const float pivotY = plot.getY() + 0.14f * plot.getHeight();
    return juce::AffineTransform::translation(-pivotX, -pivotY)
        .scaled(sx, sy)
        .translated(pivotX, pivotY - depth * 0.03f * plot.getHeight());
}

juce::Rectangle<float> AnalysisGraph::plotBounds() const noexcept
{
    return window.withTrimmedTop(captionHeight)
        .withTrimmedBottom(axisStripHeight)
        .withTrimmedLeft(leftPlotMargin)
        .withTrimmedRight(rightAxisMargin);
}

void AnalysisGraph::makeCurtain(const ResponsePlot::Points &depth)
{
    const auto plot = plotBounds();
    if (plot.isEmpty())
        return;

    const auto maxIt = std::max_element(depth.begin(), depth.end());
    const auto peakIdx = static_cast<std::size_t>(std::distance(depth.begin(), maxIt));
    peakCutDb = *maxIt;
    peakCutHz = response.frequencies()[peakIdx];

    constexpr double minimumVisibleCutDb = 0.05;
    for (std::size_t layer = 0; layer < curtain.size(); ++layer)
    {
        auto &path = curtain[layer];
        path.clear();
        if (peakCutDb < minimumVisibleCutDb || bypassed)
            continue;

        const float frac = static_cast<float>(layer + 1) / static_cast<float>(curtain.size());
        path.startNewSubPath(plot.getX(), plot.getY());
        for (std::size_t i = 0; i < depth.size(); ++i)
        {
            const float x = xForFrequency(response.frequencies()[i]);
            const double scaledCutDb = -depth[i] * static_cast<double>(frac);
            const float y = yForDb(scaledCutDb);
            path.lineTo(x, y);
        }
        path.lineTo(plot.getRight(), plot.getY());
        path.closeSubPath();
    }

    curtainStroke.clear();
    if (peakCutDb >= minimumVisibleCutDb && !bypassed)
    {
        buildCurtainStroke(depth, plot);
        placePeakReadout(plot);
    }
    else
    {
        peakCutText.clear();
        peakTextPath.clear();
        peakChipRect = {};
    }
}

void AnalysisGraph::buildCurtainStroke(const ResponsePlot::Points &depth, const juce::Rectangle<float> &plot)
{
    juce::Path openContour;
    openContour.preallocateSpace(static_cast<int>(depth.size() * 3));
    openContour.startNewSubPath(plot.getX(), yForDb(-depth[0]));
    for (std::size_t i = 1; i < depth.size(); ++i)
        openContour.lineTo(xForFrequency(response.frequencies()[i]), yForDb(-depth[i]));
    juce::PathStrokeType{0.95f}.createStrokedPath(curtainStroke, openContour);
}

void AnalysisGraph::placePeakReadout(const juce::Rectangle<float> &plot)
{
    const float px = xForFrequency(peakCutHz);
    const float py = yForDb(-peakCutDb);
    peakMarkerPos = {px, py};
    peakCutText = juce::String(NumberFormatter::formatDb(-peakCutDb)) + " @ " +
                  juce::String(NumberFormatter::formatFrequencyHz(peakCutHz));
    peakTextPath = makeSmallTextPath(peakCutText, 9.5f, 0.04f);
    const auto tb = peakTextPath.getBounds();
    const float chipW = tb.getWidth() + 10.0f;
    const float chipH = 14.0f;
    float cx = px + 8.0f;
    if (cx + chipW > plot.getRight() - 4.0f)
        cx = px - chipW - 8.0f;
    cx = std::clamp(cx, plot.getX() + 4.0f, plot.getRight() - chipW - 4.0f);
    const float cy = std::clamp(py - chipH * 0.5f, plot.getY() + 3.0f, plot.getBottom() - chipH - 3.0f);
    peakChipRect = {cx, cy, chipW, chipH};
    placeLettering(peakTextPath, peakChipRect.getCentre());
}

void AnalysisGraph::resized()
{
    window = getLocalBounds().toFloat().reduced(12.0f, 12.0f);
    if (window.isEmpty())
        return;

    clear();
    placeLabels();
    cachesValid = false;
    rebuildFilterVisuals();
}
} // namespace spaceit::ui
