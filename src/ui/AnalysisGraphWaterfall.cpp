// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (c) 2026 Roman Zaliubovskyi

#include "AnalysisGraphDrawing.h"

namespace spaceit::ui
{
using namespace analysis_detail;

namespace
{
struct TraceStroke
{
    float rise;
    float inverseLength;
    float radius;
};

float distanceToTrace(float relativeRow, const TraceStroke &stroke) noexcept
{
    const auto [dy, invLen, radius] = stroke;
    const auto radiusSquared = radius * radius;
    const float yr = relativeRow;
    const float dot = 0.5f + yr * dy;
    float dist = 0.0f;
    if (dot <= 0.0f)
    {
        const float d2 = 0.25f + yr * yr;
        if (d2 >= radiusSquared)
            return radius;
        dist = std::sqrt(d2);
    }
    else if (dot >= 1.0f + dy * dy)
    {
        const float dyp = yr - dy;
        const float d2 = 0.25f + dyp * dyp;
        if (d2 >= radiusSquared)
            return radius;
        dist = std::sqrt(d2);
    }
    else
    {
        dist = std::abs(0.5f * dy - yr) * invLen;
    }
    return dist;
}

struct TraceSegment
{
    float startY;
    float endY;
    float startNormalised;
    float endNormalised;
};

struct TraceSkirt
{
    float middleY;
    float opacity;
};
} // namespace

struct AnalysisGraph::WaterfallLayer
{
    float lr{}, lg{}, lb{}, lineAlpha{}, halfW{};
};

struct AnalysisGraph::WaterfallViewport
{
    std::size_t recent;
    double time;
    int width;
    juce::Rectangle<float> plot;
    float screenOpacity;
    float noKeyScale;
};

struct AnalysisGraph::WaterfallColumn
{
    float *accR;
    float *accG;
    float *accB;
    float *accA;
    float *rem;
    int activeRows{};
    int minRow{};

    void clear(int height)
    {
        const auto bytes = static_cast<std::size_t>(height) * sizeof(float);
        std::memset(accR, 0, bytes);
        std::memset(accG, 0, bytes);
        std::memset(accB, 0, bytes);
        std::memset(accA, 0, bytes);
        std::fill_n(rem, height, 1.0f);
        activeRows = minRow = height;
    }

    void paintTrace(const TraceSegment &segment, const WaterfallLayer &m, float skirtAlpha)
    {
        auto [y0, y1, startNormalised, endNormalised] = segment;
        const bool v0 = std::isfinite(y0);
        const bool v1 = std::isfinite(y1);
        if (!v0 && !v1)
            return;
        if (!v0)
            y0 = y1;
        else if (!v1)
            y1 = y0;

        const float yLow = std::min(y0, y1);
        if (yLow >= static_cast<float>(activeRows) + 1.5f)
            return;
        const float yHigh = std::max(y0, y1);
        const float yMid = 0.5f * (y0 + y1);
        const float nyMid = 0.5f * (startNormalised + endNormalised);
        const float floorFade = std::clamp((0.994f - nyMid) * 80.0f, 0.14f, 1.0f);

        const float effLineAlpha = m.lineAlpha * floorFade;
        const float dy = y1 - y0;
        const float rEdge = m.halfW + 0.52f;

        const int firstRow = std::max(0, static_cast<int>(std::floor(yLow - rEdge)));
        const int lastRow = std::min(activeRows - 1, static_cast<int>(std::ceil(yHigh + rEdge)));
        if (firstRow <= lastRow)
        {
            minRow = std::min(minRow, firstRow);
            const bool shallow = std::abs(dy) < 0.75f;
            const TraceStroke stroke{.rise = dy,
                                     .inverseLength = shallow ? (1.0f / std::sqrt(1.0f + dy * dy))
                                                              : std::sqrt(1.0f / (1.0f + dy * dy)),
                                     .radius = rEdge};
            for (int row = firstRow; row <= lastRow; ++row)
            {
                const float center = static_cast<float>(row) + 0.5f;
                const float distance = shallow ? std::abs(center - yMid) * stroke.inverseLength
                                               : distanceToTrace(center - y0, stroke);
                const float coverage = std::clamp(rEdge - distance, 0.0f, 1.0f);
                if (coverage > 0.0f)
                    blendStroke(row, std::clamp(effLineAlpha * coverage, 0.0f, 1.0f), m);
            }
        }
        paintSkirt({.middleY = yMid, .opacity = skirtAlpha});
    }

    void blendStroke(int row, float opacity, const WaterfallLayer &layer)
    {
        const float applied = rem[row] * opacity;
        accR[row] += applied * layer.lr;
        accG[row] += applied * layer.lg;
        accB[row] += applied * layer.lb;
        accA[row] += applied;
        rem[row] *= 1.0f - opacity;
    }

    void paintSkirt(TraceSkirt skirt)
    {
        const auto [yMid, skirtAlpha] = skirt;
        constexpr float srCol = 19.0f / 255.0f, sgCol = 16.0f / 255.0f, sbCol = 14.0f / 255.0f;
        const int sStart = std::max(0, static_cast<int>(std::floor(yMid + 0.25f)));
        const int sFirst = std::max(sStart, static_cast<int>(std::ceil(yMid)));
        if (sStart < activeRows)
            minRow = std::min(minRow, sStart);
        if (sStart < std::min(sFirst, activeRows))
        {
            const int py = sStart;
            const float edgeCov = std::clamp((static_cast<float>(py) + 1.0f) - yMid, 0.0f, 1.0f);
            const float a = skirtAlpha * edgeCov;
            const auto u = static_cast<std::size_t>(py);
            const float k = rem[u] * a;
            accR[u] += k * srCol;
            accG[u] += k * sgCol;
            accB[u] += k * sbCol;
            accA[u] += k;
            rem[u] *= (1.0f - a);
        }
        const float oneMinusSkirt = 1.0f - skirtAlpha;
        const float srSkirt = srCol * skirtAlpha;
        const float sgSkirt = sgCol * skirtAlpha;
        const float sbSkirt = sbCol * skirtAlpha;
        for (int py = sFirst; py < activeRows; ++py)
        {
            const float r = rem[py];
            accR[py] += r * srSkirt;
            accG[py] += r * sgSkirt;
            accB[py] += r * sbSkirt;
            accA[py] += r * skirtAlpha;
            rem[py] = r * oneMinusSkirt;
        }
        while (activeRows > sStart && rem[activeRows - 1] < 0.004f)
            --activeRows;
    }

    static std::uint8_t quantizeChannel(float level, std::uint8_t upper) noexcept
    {
        return static_cast<std::uint8_t>(std::clamp(level * 255.0f + 0.5f, 0.0f, static_cast<float>(upper)));
    }

    void copyToBitmap(juce::Image::BitmapData &bmp, int px) const
    {
        const auto h = bmp.height;
        const std::ptrdiff_t rowStride = bmp.lineStride;
        const std::ptrdiff_t pxStride = bmp.pixelStride;
        auto *const bmpData = bmp.data;
        std::uint8_t *colPtr = bmpData + static_cast<std::ptrdiff_t>(px) * pxStride;
        for (int py = 0; py < minRow; ++py, colPtr += rowStride)
            reinterpret_cast<juce::PixelARGB *>(colPtr)->setARGB(0, 0, 0, 0);
        for (int py = minRow; py < h; ++py, colPtr += rowStride)
        {
            const auto a8 = quantizeChannel(accA[py], 255);
            auto *dst = reinterpret_cast<juce::PixelARGB *>(colPtr);
            if (a8 == 0)
            {
                dst->setARGB(0, 0, 0, 0);
            }
            else
            {
                const auto r8 = quantizeChannel(accR[py], a8);
                const auto g8 = quantizeChannel(accG[py], a8);
                const auto b8 = quantizeChannel(accB[py], a8);
                dst->setARGB(a8, r8, g8, b8);
            }
        }
    }
};

AnalysisGraph::WaterfallLayer AnalysisGraph::placeWaterfallLayer(std::size_t age,
                                                                 const WaterfallViewport &viewport)
{
    const auto &[recent, now, width, plot, screenOpacity, noKeyScale] = viewport;
    const float plotW = plot.getWidth(), plotH = plot.getHeight();
    const float wfScale = static_cast<float>(cachedScale);
    const float pivotX = 0.5f * plotW;
    const float pivotY = 0.14f * plotH;
    const float nanY = std::numeric_limits<float>::quiet_NaN();
    constexpr float lutScale = static_cast<float>(Ribbon::lutSize - 1);
    const auto &r = history[(recent + historySize - age) % historySize];
    const float depth = historySize > 1 ? static_cast<float>(age) / static_cast<float>(historySize - 1) : 0.0f;
    const auto decay = static_cast<float>(std::exp(-std::max(0.0, now - r.arrival) / 1.40));
    const auto cIdx =
        std::clamp(static_cast<std::size_t>((1.0f - depth) * 5.0f), std::size_t{0}, std::size_t{5});
    const juce::Colour col{historyColours[cIdx]};

    WaterfallLayer m;
    const float sx = 1.0f - 0.042f * depth;
    const float sy = 1.0f - 0.055f * depth;
    const float invSx = 1.0f / sx;
    const float shiftY = depth * 0.03f * plotH;
    m.lr = col.getFloatRed();
    m.lg = col.getFloatGreen();
    m.lb = col.getFloatBlue();
    m.lineAlpha = (0.13f + 0.44f * (1.0f - depth)) * decay * screenOpacity * noKeyScale;
    m.halfW = 0.72f - 0.34f * depth;

    const float stepT = invSx / (wfScale * plotW);
    float t = ((-pivotX) * invSx + pivotX) / plotW;
    for (int px = 0; px <= width; ++px, t += stepT)
    {
        const std::size_t slot = static_cast<std::size_t>(px) * historySize + age;
        if (t < 0.0f || t > 1.0f)
        {
            wfColY[slot] = nanY;
            wfColNy[slot] = 1.0f;
            continue;
        }
        const float fIdx = t * lutScale;
        const auto i0 = std::min(static_cast<std::size_t>(fIdx), Ribbon::lutSize - 2);
        const float u = fIdx - static_cast<float>(i0);
        const float ny = r.pchipLutY[i0] + u * (r.pchipLutY[i0 + 1] - r.pchipLutY[i0]);
        const float ly = pivotY + (ny * plotH - pivotY) * sy - shiftY;
        wfColY[slot] = ly * wfScale;
        wfColNy[slot] = ny;
    }
    return m;
}

void AnalysisGraph::rasterizeWaterfallColumns(juce::Image::BitmapData &bitmap,
                                              std::span<const WaterfallLayer> layers, float skirtAlpha)
{
    WaterfallColumn column{wfAccumR.data(), wfAccumG.data(), wfAccumB.data(), wfAccumA.data(), wfRem.data()};
    for (int px = 0; px < bitmap.width; ++px)
    {
        column.clear(bitmap.height);
        const auto offset = static_cast<std::size_t>(px) * historySize;
        const auto next = offset + historySize;
        for (std::size_t age = 1; age < layers.size(); ++age)
            column.paintTrace({.startY = wfColY[offset + age],
                               .endY = wfColY[next + age],
                               .startNormalised = wfColNy[offset + age],
                               .endNormalised = wfColNy[next + age]},
                              layers[age], skirtAlpha);
        column.copyToBitmap(bitmap, px);
    }
}

void AnalysisGraph::rebuildWaterfallCache()
{
    if (!waterfallCache.isValid() || window.isEmpty())
        return;

    const int w = waterfallCache.getWidth();
    const int h = waterfallCache.getHeight();
    if (w <= 0 || h <= 0 || static_cast<int>(wfRem.size()) < h)
        return;

    juce::Image::BitmapData bmp(waterfallCache, juce::Image::BitmapData::writeOnly);
    if (lineCount <= 1)
    {
        for (int py = 0; py < h; ++py)
            std::memset(bmp.getLinePointer(py), 0, static_cast<std::size_t>(w) * bmp.pixelStride);
        return;
    }

    const float screenOpacity = bypassed ? 0.30f : 1.0f;
    const float noKeyScale = (!isOutput && !keyActive && !frozen) ? 0.35f : 1.0f;
    const auto recent = (cursor + historySize - 1) % historySize;
    const double now = (frozen || holding || bypassed) ? history[recent].arrival : time;
    wfLastRenderTime = now;
    const auto plot = plotBounds();
    const float plotW = plot.getWidth();
    const float plotH = plot.getHeight();
    if (plotW <= 1.0f || plotH <= 1.0f)
        return;

    if (wfColY.size() < historySize * (static_cast<std::size_t>(w) + 1))
        return;

    // PCHIP lookup is stored by column before compositing the layers front to back.
    std::array<WaterfallLayer, historySize> layers{};
    const WaterfallViewport viewport{.recent = recent,
                                     .time = now,
                                     .width = w,
                                     .plot = plot,
                                     .screenOpacity = screenOpacity,
                                     .noKeyScale = noKeyScale};
    for (std::size_t age = 1; age < lineCount; ++age)
        layers[age] = placeWaterfallLayer(age, viewport);
    rasterizeWaterfallColumns(bmp, std::span(layers).first(lineCount), 0.66f * screenOpacity);
}
} // namespace spaceit::ui
