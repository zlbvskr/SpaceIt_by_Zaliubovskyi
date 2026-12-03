// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (c) 2026 Roman Zaliubovskyi

#include "AnalysisGraphDrawing.h"

namespace spaceit::ui
{
using namespace analysis_detail;

void AnalysisGraph::rebuildStaticCaches(int targetScale)
{
    if (window.isEmpty())
        return;

    cachedScale = std::clamp(targetScale, 1, 2);
    const auto scale = juce::AffineTransform::scale(static_cast<float>(cachedScale));
    const int width = std::max(1, static_cast<int>(std::ceil(window.getWidth())) * cachedScale);
    const int height = std::max(1, static_cast<int>(std::ceil(window.getHeight())) * cachedScale);
    const auto localWin = window.withPosition(0.0f, 0.0f);
    const auto localPlot = plotBounds().translated(-window.getX(), -window.getY());
    resizeWaterfallStorage(localPlot);

    const auto layer = [&](auto draw) {
        juce::Image image(juce::Image::ARGB, width, height, true, juce::SoftwareImageType{});
        juce::Graphics g(image);
        g.addTransform(scale);
        draw(g);
        return image;
    };
    staticBgCache = layer([&](auto &g) { drawGlass(g, localWin); });
    axesCache = layer([&](auto &g) {
        drawLevelAxis(g, localPlot, localWin.getRight());
        drawFrequencyAxis(g, localWin, localPlot);
    });

    combinedBgAxesCache = juce::Image(juce::Image::ARGB, width, height, true, juce::SoftwareImageType{});
    juce::Graphics combined(combinedBgAxesCache);
    combined.drawImageAt(staticBgCache, 0, 0);
    combined.drawImageAt(axesCache, 0, 0);

    const int glareW = std::max(1, static_cast<int>(std::ceil(window.getWidth() * 0.57f)) * cachedScale);
    glareCache = juce::Image(juce::Image::ARGB, glareW, height, true, juce::SoftwareImageType{});
    juce::Graphics reflection(glareCache);
    reflection.addTransform(scale);
    drawReflection(reflection, localWin);
    cachesValid = true;
}

void AnalysisGraph::resizeWaterfallStorage(const juce::Rectangle<float> &localPlot)
{
    const int wfW = std::max(1, static_cast<int>(std::ceil(localPlot.getWidth())) * cachedScale);
    const int wfH = std::max(1, static_cast<int>(std::ceil(localPlot.getHeight())) * cachedScale);
    waterfallCache = juce::Image(juce::Image::ARGB, wfW, wfH, true, juce::SoftwareImageType{});
    wfAccumR.assign(static_cast<std::size_t>(wfH), 0.0f);
    wfAccumG.assign(static_cast<std::size_t>(wfH), 0.0f);
    wfAccumB.assign(static_cast<std::size_t>(wfH), 0.0f);
    wfAccumA.assign(static_cast<std::size_t>(wfH), 0.0f);
    wfRem.assign(static_cast<std::size_t>(wfH), 1.0f);
    wfColY.assign(historySize * (static_cast<std::size_t>(wfW) + 1), std::numeric_limits<float>::quiet_NaN());
    wfColNy.assign(historySize * (static_cast<std::size_t>(wfW) + 1), 1.0f);
    waterfallDirty = true;
}

void AnalysisGraph::drawGlass(juce::Graphics &g, const juce::Rectangle<float> &localWin)
{
    g.setGradientFill(juce::ColourGradient{juce::Colour{0xff171310}, 0.0f, 0.0f, juce::Colour{0xff0f0d0b}, 0.0f,
                                           localWin.getHeight(), false});
    g.fillRoundedRectangle(localWin, 3.0f);

    // Caption shade strip
    g.setGradientFill(juce::ColourGradient{juce::Colour{0xff0c0b09}.withAlpha(0.76f), 0.0f, 0.0f,
                                           juce::Colour{0xff0c0b09}.withAlpha(0.0f), 0.0f, captionHeight + 4.0f,
                                           false});
    g.fillRect(localWin.getX(), localWin.getY(), localWin.getWidth(), captionHeight + 4.0f);

    // 3-layer recessed inner glass shadow (contact + key + ambient)
    g.setGradientFill(juce::ColourGradient{juce::Colour{0xff050403}.withAlpha(0.75f), 0.0f, 0.0f,
                                           juce::Colour{0xff050403}.withAlpha(0.0f), 0.0f, 13.0f, false});
    g.fillRect(0.0f, 0.0f, localWin.getWidth(), 13.0f);
    g.setGradientFill(juce::ColourGradient{juce::Colour{0xff050403}.withAlpha(0.58f), 0.0f, 0.0f,
                                           juce::Colour{0xff050403}.withAlpha(0.0f), 11.0f, 0.0f, false});
    g.fillRect(0.0f, 0.0f, 11.0f, localWin.getHeight());
    g.setGradientFill(juce::ColourGradient{juce::Colour{0xff050403}.withAlpha(0.36f), 0.0f,
                                           localWin.getHeight(), juce::Colour{0xff050403}.withAlpha(0.0f), 0.0f,
                                           localWin.getHeight() - 8.0f, false});
    g.fillRect(0.0f, localWin.getHeight() - 8.0f, localWin.getWidth(), 8.0f);
}

void AnalysisGraph::drawReflection(juce::Graphics &g, const juce::Rectangle<float> &localWin)
{
    juce::Path gp;
    renderGlarePath(gp, localWin);
    g.setGradientFill(juce::ColourGradient{juce::Colours::white.withAlpha(reflectionMaxAlpha), 0.0f, 0.0f,
                                           juce::Colours::white.withAlpha(0.0f), 0.38f * localWin.getWidth(),
                                           0.44f * localWin.getHeight(), false});
    g.fillPath(gp);
}

void AnalysisGraph::drawLevelAxis(juce::Graphics &g, const juce::Rectangle<float> &localPlot,
                                  float rightEdge) const
{
    // Subtle champagne axis lines + right-aligned dB labels (clear of top-left glare!)
    g.setColour(juce::Colour{0xffdfd4c1}.withAlpha(0.11f));
    for (const double db : {0.0, -30.0, -60.0})
    {
        const float y = localPlot.getY() +
                        static_cast<float>(SpectrumAnalyzer::normalizedYForDb(db)) * localPlot.getHeight();
        g.fillRect(localPlot.getX(), y, localPlot.getWidth(), 0.65f);
    }
    g.setColour(juce::Colour{0xffd9c29e}.withAlpha(champagneAlpha));
    for (const std::pair<double, const char *> lbl :
         {std::pair{0.0, "0"}, std::pair{-30.0, "-30"}, std::pair{-60.0, "-60"}})
    {
        const float y = localPlot.getY() + static_cast<float>(SpectrumAnalyzer::normalizedYForDb(lbl.first)) *
                                               localPlot.getHeight();
        auto p = makeSmallTextPath(lbl.second, 8.2f, 0.03f);
        const auto b = p.getBounds();
        const float ty = std::clamp(y, localPlot.getY() + b.getHeight() * 0.5f + 1.0f,
                                    localPlot.getBottom() - b.getHeight() * 0.5f);
        p.applyTransform(
            juce::AffineTransform::translation(rightEdge - 4.5f - b.getRight(), ty - b.getCentreY()));
        g.fillPath(p);
    }
}

void AnalysisGraph::drawFrequencyAxis(juce::Graphics &g, const juce::Rectangle<float> &localWin,
                                      const juce::Rectangle<float> &localPlot) const
{
    // Bottom frequency ticks & labels (20, 50, 100, 200, 500, 1k, 2k, 5k, 10k, 20k)
    constexpr std::array<std::pair<double, const char *>, 10> freqMarks{{{20.0, "20"},
                                                                         {50.0, "50"},
                                                                         {100.0, "100"},
                                                                         {200.0, "200"},
                                                                         {500.0, "500"},
                                                                         {1000.0, "1k"},
                                                                         {2000.0, "2k"},
                                                                         {5000.0, "5k"},
                                                                         {10000.0, "10k"},
                                                                         {20000.0, "20k"}}};
    for (const auto &[hz, text] : freqMarks)
    {
        const float x = localPlot.getX() + static_cast<float>(SpectrumAnalyzer::normalizedXForFrequency(hz)) *
                                               localPlot.getWidth();
        g.setColour(juce::Colour{0xffdfd4c1}.withAlpha(0.10f));
        g.fillRect(x - 0.3f, localPlot.getY(), 0.6f, localPlot.getHeight());
        g.setColour(juce::Colour{0xffd9c29e}.withAlpha(champagneAlpha * 0.72f));
        g.fillRect(x - 0.35f, localPlot.getBottom(), 0.7f, 2.5f);

        g.setColour(juce::Colour{0xffd9c29e}.withAlpha(champagneAlpha));
        auto p = makeSmallTextPath(text, 8.0f, 0.02f);
        const auto b = p.getBounds();
        const float cx = std::clamp(x, localPlot.getX() + b.getWidth() * 0.5f + 1.0f,
                                    localWin.getRight() - rightAxisMargin * 0.45f - b.getWidth() * 0.5f);
        placeLettering(p, {cx, localPlot.getBottom() + axisStripHeight * 0.54f});
        g.fillPath(p);
    }
}

} // namespace spaceit::ui
