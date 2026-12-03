// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (c) 2026 Roman Zaliubovskyi

#pragma once

#include "AnalysisGraph.h"
#include "EngravingRenderer.h"
#include "NumberFormatter.h"

#include "dsp/KeyRange.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <limits>
#include <numbers>
#include <vector>

namespace spaceit::ui::analysis_detail
{
inline constexpr float champagneAlpha = 0.55f;
inline constexpr float captionHeight = 18.0f;
inline constexpr float axisStripHeight = 14.0f;
inline constexpr float rightAxisMargin = 22.0f;
inline constexpr float leftPlotMargin = 8.0f;
inline constexpr float reflectionMaxAlpha = 0.075f; // Strictly <= 8% glare

inline constexpr std::array<juce::uint32, 6> historyColours{0xffa56837, 0xffb37541, 0xffc0834d,
                                                            0xffcc915b, 0xffd7a16b, 0xffe4b682};

inline void appendPchipCurve(juce::Path &path, const double *xs, const double *ys, const double *slopes,
                             std::size_t startIdx, std::size_t endIdx, const juce::Rectangle<float> &plot,
                             bool startNew)
{
    if (endIdx <= startIdx)
        return;
    if (startNew)
        path.startNewSubPath(static_cast<float>(xs[startIdx]), static_cast<float>(ys[startIdx]));
    for (std::size_t i = startIdx; i < endIdx; ++i)
    {
        const double h = xs[i + 1] - xs[i];
        const double c1x = xs[i] + h / 3.0;
        const double c1y = std::clamp(ys[i] + (h / 3.0) * slopes[i], static_cast<double>(plot.getY()),
                                      static_cast<double>(plot.getBottom()));
        const double c2x = xs[i + 1] - h / 3.0;
        const double c2y = std::clamp(ys[i + 1] - (h / 3.0) * slopes[i + 1], static_cast<double>(plot.getY()),
                                      static_cast<double>(plot.getBottom()));
        path.cubicTo(static_cast<float>(c1x), static_cast<float>(c1y), static_cast<float>(c2x),
                     static_cast<float>(c2y), static_cast<float>(xs[i + 1]), static_cast<float>(ys[i + 1]));
    }
}

inline juce::Path makeSpectrumPath(const SpectrumAnalyzer::CurveDb &curveDb, const SpectrumAnalyzer &analyzer,
                                   const juce::Rectangle<float> &plot)
{
    constexpr std::size_t count = SpectrumAnalyzer::nodeCount;
    std::array<double, count> xs{};
    std::array<double, count> ys{};
    std::array<double, count> slopes{};
    const auto &freqsHz = analyzer.nodeFrequenciesHz();
    for (std::size_t i = 0; i < count; ++i)
    {
        xs[i] = static_cast<double>(plot.getX()) +
                SpectrumAnalyzer::normalizedXForFrequency(freqsHz[i]) * static_cast<double>(plot.getWidth());
        ys[i] = static_cast<double>(plot.getY()) +
                SpectrumAnalyzer::normalizedYForDb(curveDb[i]) * static_cast<double>(plot.getHeight());
    }
    SpectrumAnalyzer::computePchipSlopes({.x = xs, .y = ys}, slopes);

    juce::Path path;
    path.preallocateSpace(static_cast<int>(count * 4 + 12));
    appendPchipCurve(path, xs.data(), ys.data(), slopes.data(), 0, count - 1, plot, true);
    return path;
}

inline void populateHatching(juce::Path &target, const juce::Rectangle<float> &zone)
{
    target.clear();
    if (zone.getWidth() < 1.5f || zone.getHeight() < 1.5f)
        return;

    constexpr float spacing = 9.0f;
    const float span = zone.getWidth() + zone.getHeight();
    const auto last = static_cast<int>(span / spacing);
    target.preallocateSpace(last * 3 + 4);
    for (int stripe = 0; stripe <= last; ++stripe)
    {
        const float d = static_cast<float>(stripe) * spacing;
        if (d > span)
            break;
        const float x0 = zone.getX() + std::max(0.0f, d - zone.getHeight());
        const float y0 = zone.getY() + std::min(zone.getHeight(), d);
        const float x1 = zone.getX() + std::min(zone.getWidth(), d);
        const float y1 = zone.getY() + std::max(0.0f, d - zone.getWidth());
        if (x1 > x0 + 0.4f || y0 > y1 + 0.4f)
        {
            target.startNewSubPath(x0, y0);
            target.lineTo(x1, y1);
        }
    }
}

inline void renderGlarePath(juce::Path &p, const juce::Rectangle<float> &window)
{
    p.clear();
    p.startNewSubPath(window.getX(), window.getY());
    p.lineTo(window.getX() + 0.56f * window.getWidth(), window.getY());
    p.lineTo(window.getX() + 0.24f * window.getWidth(), window.getBottom());
    p.lineTo(window.getX(), window.getBottom());
    p.closeSubPath();
}

inline void placeLettering(juce::Path &path, juce::Point<float> centre)
{
    const auto b = path.getBounds();
    if (!b.isEmpty())
        path.applyTransform(
            juce::AffineTransform::translation(centre.x - b.getCentreX(), centre.y - b.getCentreY()));
}

inline int readSlopeChoice(const juce::RangedAudioParameter *p) noexcept
{
    if (p == nullptr)
        return 24;
    const int idx = std::clamp(static_cast<int>(std::lround(p->getValue() * 2.0f)), 0, 2);
    return idx == 0 ? 12 : (idx == 1 ? 24 : 48);
}

inline double readEdgeClampHz(double proposed, double opposite, bool isLow) noexcept
{
    constexpr double minHz = 20.0, maxHz = 20000.0;
    const double ratio =
        std::exp2(1.0 / 16.0) * (1.0 + 4.0 * static_cast<double>(std::numeric_limits<float>::epsilon()));
    if (isLow)
    {
        if (opposite < minHz * ratio)
            return minHz;
        return std::clamp(proposed, minHz, std::min(maxHz, opposite / ratio));
    }
    if (opposite > maxHz / ratio)
        return maxHz;
    return std::clamp(proposed, std::max(minHz, opposite * ratio), maxHz);
}
} // namespace spaceit::ui::analysis_detail
