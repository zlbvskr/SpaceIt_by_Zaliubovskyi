// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (c) 2026 Roman Zaliubovskyi

#include "AnalysisGraphDrawing.h"

namespace spaceit::ui
{
using namespace analysis_detail;

void AnalysisGraph::paint(juce::Graphics &g)
{
    if (window.isEmpty())
        return;

    const int targetScale = g.getInternalContext().getPhysicalPixelScaleFactor() > 1.25f ? 2 : 1;
    if (!cachesValid || targetScale != cachedScale)
        rebuildStaticCaches(targetScale);

    const float screenOpacity = bypassed ? 0.30f : 1.0f;

    const auto plot = plotBounds();
    paintBackground(g, screenOpacity);
    {
        juce::Graphics::ScopedSaveState clipState(g);
        g.reduceClipRegion(plot.getSmallestIntegerContainer());
        paintSpectrum(g, plot, screenOpacity);
        if (haveGhost && !ghost.isEmpty())
        {
            g.setColour(juce::Colour{0xffdfd0b8}.withAlpha(0.32f * screenOpacity));
            g.fillPath(ghost);
        }
        const float lowX = xForFrequency(lowCutHz);
        const float highX = xForFrequency(highCutHz);
        paintKeyRangeShade(g, plot, {.low = lowX, .high = highX}, screenOpacity);
        paintAttenuation(g, screenOpacity);
        paintKeyEdgeLines(g, plot, {.low = lowX, .high = highX}, screenOpacity);
        paintReadouts(g, plot, screenOpacity);
    }
    paintHandles(g, screenOpacity);
    paintGlare(g);
    paintCaptions(g, screenOpacity);
}

void AnalysisGraph::paintBackground(juce::Graphics &g, float screenOpacity)
{
    if (!cachesValid)
        return;

    const int winX = juce::roundToInt(window.getX());
    const int winY = juce::roundToInt(window.getY());
    const auto blit = [&](const juce::Image &layer, float opacity) {
        if (!layer.isValid())
            return;
        g.setOpacity(opacity);
        if (cachedScale == 1)
            g.drawImageAt(layer, winX, winY);
        else
            g.drawImage(layer, window, juce::RectanglePlacement::stretchToFit);
    };
    if (!bypassed && combinedBgAxesCache.isValid())
    {
        blit(combinedBgAxesCache, 1.0f);
        return;
    }

    blit(staticBgCache, 1.0f);
    if (axesCache.isValid())
    {
        blit(axesCache, screenOpacity);
        g.setOpacity(1.0f);
    }
}

void AnalysisGraph::paintHistoricalRibbons(juce::Graphics &g, const juce::Rectangle<float> &plot)
{
    const bool blitOneToOne = (cachedScale == 1);

    if (lineCount > 1)
    {
        if (waterfallDirty)
        {
            rebuildWaterfallCache();
            waterfallDirty = false;
        }
        if (waterfallCache.isValid())
        {
            g.setOpacity(1.0f);
            if (blitOneToOne)
                g.drawImageAt(waterfallCache, juce::roundToInt(plot.getX()), juce::roundToInt(plot.getY()));
            else
                g.drawImage(waterfallCache, plot, juce::RectanglePlacement::stretchToFit);
        }
    }
}

void AnalysisGraph::paintSpectrum(juce::Graphics &g, const juce::Rectangle<float> &plot, float screenOpacity)
{
    if (lineCount == 0)
        return;

    const auto recent = (cursor + historySize - 1) % historySize;
    const auto &front = history[recent];
    const auto now = (frozen || holding || bypassed) ? front.arrival : time;
    const float noKeyScale = (!isOutput && !keyActive && !frozen) ? 0.35f : 1.0f;
    const auto decay = static_cast<float>(std::exp(-std::max(0.0, now - front.arrival) / 1.40));

    paintHistoricalRibbons(g, plot);

    g.setColour(juce::Colour{0xff120f0d}.withAlpha(0.78f * screenOpacity));
    g.fillPath(frontSkirt);

    // Calm subtle baseline rule along -90 dB floor; glow + bright 1.5 px only over active segments
    g.setColour(juce::Colour{historyColours[2]}.withAlpha(0.18f * decay * screenOpacity * noKeyScale));
    g.fillRect(plot.getX(), plot.getBottom() - 0.7f, plot.getWidth(), 0.7f);

    if ((isOutput || keyActive || frozen) && !frontGlowOuter.isEmpty())
    {
        g.setColour(juce::Colour{historyColours[4]}.withAlpha(0.11f * decay * screenOpacity));
        g.fillPath(frontGlowOuter);
        g.setColour(juce::Colour{historyColours[5]}.withAlpha(0.24f * decay * screenOpacity));
        g.fillPath(frontGlowInner);
    }
    if (!frontStroke.isEmpty())
    {
        g.setColour(juce::Colour{0xfff6dfc0}.withAlpha(0.96f * decay * screenOpacity * noKeyScale));
        g.fillPath(frontStroke);
    }
}

void AnalysisGraph::paintKeyRangeShade(juce::Graphics &g, const juce::Rectangle<float> &plot,
                                       CutoffColumns columns, float screenOpacity)
{
    const auto [lowX, highX] = columns;
    if (lowCutHz > 20.05 && lowX > plot.getX())
    {
        const juce::Rectangle<float> leftExcl{plot.getX(), plot.getY(), lowX - plot.getX(), plot.getHeight()};
        g.setColour(juce::Colour{0xff080706}.withAlpha(0.42f));
        g.fillRect(leftExcl);
        g.setColour(juce::Colour{0xffd4b88e}.withAlpha(0.13f * screenOpacity));
        g.fillPath(lowHatchPath);
    }
    if (highCutHz < 19950.0 && highX < plot.getRight())
    {
        const juce::Rectangle<float> rightExcl{highX, plot.getY(), plot.getRight() - highX, plot.getHeight()};
        g.setColour(juce::Colour{0xff080706}.withAlpha(0.42f));
        g.fillRect(rightExcl);
        g.setColour(juce::Colour{0xffd4b88e}.withAlpha(0.13f * screenOpacity));
        g.fillPath(highHatchPath);
    }
}

void AnalysisGraph::paintAttenuation(juce::Graphics &g, float screenOpacity)
{
    if (!showsAttenuation())
        return;

    for (std::size_t layer = 0; layer < curtain.size(); ++layer)
    {
        const float frac = static_cast<float>(curtain.size() - layer) / static_cast<float>(curtain.size());
        g.setColour(juce::Colour{0xffd38047}.withAlpha((0.045f + 0.045f * frac) * screenOpacity));
        g.fillPath(curtain[layer]);
    }
    if (!curtainStroke.isEmpty())
    {
        g.setColour(juce::Colour{0xffe3965f}.withAlpha(0.62f * screenOpacity));
        g.fillPath(curtainStroke);
    }
}

void AnalysisGraph::paintKeyEdgeLines(juce::Graphics &g, const juce::Rectangle<float> &plot,
                                      CutoffColumns columns, float screenOpacity)
{
    const auto [lowX, highX] = columns;
    if (!slopeCurvePath.isEmpty())
    {
        g.setColour(juce::Colour{0xffe2c191}.withAlpha((isOutput ? 0.52f : 0.76f) * screenOpacity));
        g.fillPath(slopeCurvePath);
    }
    g.setColour(juce::Colour{0xffdfc194}.withAlpha(
        (hoveredHandle == Handle::low || activeHandle == Handle::low ? 0.88f : 0.55f) * screenOpacity));
    g.fillRect(lowX - 0.45f, plot.getY(), 0.9f, plot.getHeight());
    g.setColour(juce::Colour{0xffdfc194}.withAlpha(
        (hoveredHandle == Handle::high || activeHandle == Handle::high ? 0.88f : 0.55f) * screenOpacity));
    g.fillRect(highX - 0.45f, plot.getY(), 0.9f, plot.getHeight());
}

void AnalysisGraph::paintReadouts(juce::Graphics &g, const juce::Rectangle<float> &plot, float screenOpacity)
{
    if (showsAttenuation() && !peakTextPath.isEmpty())
    {
        g.setColour(juce::Colour{0xffe3965f}.withAlpha(0.55f * screenOpacity));
        g.fillRect(peakMarkerPos.x - 0.35f, plot.getY(), 0.7f, std::max(0.0f, peakMarkerPos.y - plot.getY()));
        g.setColour(juce::Colour{0xfff1af7b}.withAlpha(0.92f * screenOpacity));
        g.fillEllipse(peakMarkerPos.x - 2.6f, peakMarkerPos.y - 2.6f, 5.2f, 5.2f);
        g.setColour(juce::Colour{0xff181411}.withAlpha(0.88f * screenOpacity));
        g.fillRoundedRectangle(peakChipRect, 2.5f);
        g.setColour(juce::Colour{0xffc68857}.withAlpha(0.66f * screenOpacity));
        g.drawRoundedRectangle(peakChipRect, 2.5f, 0.7f);
        g.setColour(juce::Colour{0xfff2c59f}.withAlpha(0.94f * screenOpacity));
        g.fillPath(peakTextPath);
    }

    // Hover/Drag value chip inside glass
    if (chipVisible && !chipTextPath.isEmpty())
    {
        g.setColour(juce::Colour{0xff161310}.withAlpha(0.92f));
        g.fillRoundedRectangle(chipRect, 3.0f);
        g.setColour(juce::Colour{0xffdfc194}.withAlpha(0.75f));
        g.drawRoundedRectangle(chipRect, 3.0f, 0.8f);
        g.setColour(juce::Colour{0xfff4dec0});
        g.fillPath(chipTextPath);
    }
}

void AnalysisGraph::paintHandles(juce::Graphics &g, float screenOpacity)
{
    auto drawTab = [&](const juce::Path &tabPath, const juce::Path &tabStroke, bool hot) {
        if (tabPath.isEmpty())
            return;
        g.setColour(
            juce::Colour{hot ? 0xffdfc091 : 0xff706250}.withAlpha((hot ? 0.92f : 0.68f) * screenOpacity));
        g.fillPath(tabPath);
        g.setColour(juce::Colour{0xfff4dec0}.withAlpha((hot ? 0.88f : 0.48f) * screenOpacity));
        g.fillPath(tabStroke);
    };
    drawTab(lowHandlePath, lowHandleStroke, hoveredHandle == Handle::low || activeHandle == Handle::low);
    drawTab(highHandlePath, highHandleStroke, hoveredHandle == Handle::high || activeHandle == Handle::high);
}

void AnalysisGraph::paintGlare(juce::Graphics &g)
{
    const int winX = juce::roundToInt(window.getX());
    const int winY = juce::roundToInt(window.getY());
    const bool blitOneToOne = (cachedScale == 1);

    if (cachesValid && glareCache.isValid())
    {
        g.setOpacity(1.0f);
        if (blitOneToOne)
            g.drawImageAt(glareCache, winX, winY);
        else
            g.drawImage(glareCache, window.withWidth(window.getWidth() * 0.57f),
                        juce::RectanglePlacement::stretchToFit);
    }
}

void AnalysisGraph::paintCaptions(juce::Graphics &g, float screenOpacity)
{
    if (!isOutput && auditioning)
    {
        g.setColour(juce::Colour{0xffedf0f1}.withAlpha(0.90f));
        g.drawRoundedRectangle(window.expanded(1.0f), 3.5f, 1.5f);
    }
    if (holding)
    {
        g.setColour(juce::Colour{0xffd4d6d8}.withAlpha(0.32f));
        g.drawRoundedRectangle(window.reduced(1.5f), 2.5f, 0.9f);
    }

    g.setColour(juce::Colour{0xfff0ece6}.withAlpha(0.84f * screenOpacity));
    g.fillPath(title);
    if (isOutput)
    {
        g.setColour(juce::Colour{0xfff0ece6}.withAlpha(0.64f * screenOpacity));
        g.fillPath(midSide ? stereoMsLabel : stereoLrLabel);
    }
    g.setColour(juce::Colour{0xfff0ece6}.withAlpha(0.66f * screenOpacity));
    g.fillPath(unitsLabel);

    if (frozen || (isOutput && deltaActive) || (!isOutput && auditioning))
    {
        const auto &statusPath = frozen ? frozenLabel : (isOutput ? deltaLabel : auditionLabel);
        g.setColour(juce::Colour{0xffdfc59f}.withAlpha(0.86f * screenOpacity));
        g.fillPath(statusPath);
    }

    if (!isOutput && !keyActive && !frozen)
    {
        g.setColour(juce::Colour{0xffc6a783}.withAlpha(0.85f * screenOpacity));
        g.fillPath(noKeyLabel);
    }
    if (holding && !frozen)
    {
        g.setColour(juce::Colour{0xff15120f}.withAlpha(0.88f * screenOpacity));
        g.fillRoundedRectangle(heldBadgeRect, 2.5f);
        g.setColour(juce::Colour{0xffa99478}.withAlpha(0.42f * screenOpacity));
        g.drawRoundedRectangle(heldBadgeRect, 2.5f, 0.65f);
        g.setColour(juce::Colour{0xffdbc4a6}.withAlpha(0.86f * screenOpacity));
        g.fillPath(heldLabel);
    }
}

bool AnalysisGraph::showsAttenuation() const noexcept
{
    return isOutput && peakCutDb >= 0.05 && !bypassed && !deltaActive;
}
} // namespace spaceit::ui
