// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (c) 2026 Roman Zaliubovskyi

#include "FaceplateDrawing.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <vector>

namespace spaceit::ui::skin
{
namespace
{
constexpr double lobeCount = 3.0;
double lanczos(double x) noexcept
{
    if (x == 0.0)
        return 1.0;
    const double ax = std::abs(x);
    if (ax >= lobeCount)
        return 0.0;
    const double px = std::numbers::pi_v<double> * ax;
    const double pxa = px / lobeCount;
    return (std::sin(px) / px) * (std::sin(pxa) / pxa);
}

std::vector<double> filterRows(const juce::Image::BitmapData &srcData, int srcW, int srcH, int targetSize)
{
    const double scaleX = static_cast<double>(targetSize) / static_cast<double>(srcW);
    const double supportX = lobeCount / std::min(1.0, scaleX);

    std::vector<double> tmp(static_cast<std::size_t>(targetSize * srcH * 4), 0.0);
    for (int dx = 0; dx < targetSize; ++dx)
    {
        const double center = (dx + 0.5) / scaleX - 0.5;
        const int x0 = std::max(0, static_cast<int>(std::ceil(center - supportX)));
        const int x1 = std::min(srcW - 1, static_cast<int>(std::floor(center + supportX)));
        double wSum = 0.0;
        for (int sx = x0; sx <= x1; ++sx)
            wSum += lanczos((sx - center) * std::min(1.0, scaleX));
        const double invW = wSum > 0.0 ? 1.0 / wSum : 1.0;
        for (int sx = x0; sx <= x1; ++sx)
        {
            const double w = lanczos((sx - center) * std::min(1.0, scaleX)) * invW;
            for (int sy = 0; sy < srcH; ++sy)
            {
                const auto c = srcData.getPixelColour(sx, sy);
                const double alpha = static_cast<double>(c.getAlpha()) / 255.0;
                const auto idx = (static_cast<std::size_t>(sy) * static_cast<std::size_t>(targetSize) +
                                  static_cast<std::size_t>(dx)) *
                                 4;
                tmp[idx + 0] += c.getRed() * alpha * w;
                tmp[idx + 1] += c.getGreen() * alpha * w;
                tmp[idx + 2] += c.getBlue() * alpha * w;
                tmp[idx + 3] += c.getAlpha() * w;
            }
        }
    }
    return tmp;
}

void filterColumns(const std::vector<double> &tmp, const juce::Image::BitmapData &dstData, int srcH,
                   int targetSize)
{
    const double scaleY = static_cast<double>(targetSize) / static_cast<double>(srcH);
    const double supportY = lobeCount / std::min(1.0, scaleY);
    for (int dy = 0; dy < targetSize; ++dy)
    {
        const double center = (dy + 0.5) / scaleY - 0.5;
        const int y0 = std::max(0, static_cast<int>(std::ceil(center - supportY)));
        const int y1 = std::min(srcH - 1, static_cast<int>(std::floor(center + supportY)));
        double wSum = 0.0;
        for (int sy = y0; sy <= y1; ++sy)
            wSum += lanczos((sy - center) * std::min(1.0, scaleY));
        const double invW = wSum > 0.0 ? 1.0 / wSum : 1.0;
        for (int dx = 0; dx < targetSize; ++dx)
        {
            double pr = 0.0, pg = 0.0, pb = 0.0, pa = 0.0;
            for (int sy = y0; sy <= y1; ++sy)
            {
                const double w = lanczos((sy - center) * std::min(1.0, scaleY)) * invW;
                const auto idx = (static_cast<std::size_t>(sy) * static_cast<std::size_t>(targetSize) +
                                  static_cast<std::size_t>(dx)) *
                                 4;
                pr += tmp[idx + 0] * w;
                pg += tmp[idx + 1] * w;
                pb += tmp[idx + 2] * w;
                pa += tmp[idx + 3] * w;
            }
            const auto aByte = static_cast<juce::uint8>(std::clamp(std::lround(pa), 0L, 255L));
            if (aByte == 0)
            {
                dstData.setPixelColour(dx, dy, juce::Colour(0));
            }
            else
            {
                const double invA = 255.0 / std::max(1.0, pa);
                const auto rByte = static_cast<juce::uint8>(std::clamp(std::lround(pr * invA), 0L, 255L));
                const auto gByte = static_cast<juce::uint8>(std::clamp(std::lround(pg * invA), 0L, 255L));
                const auto bByte = static_cast<juce::uint8>(std::clamp(std::lround(pb * invA), 0L, 255L));
                dstData.setPixelColour(dx, dy, juce::Colour::fromRGBA(rByte, gByte, bByte, aByte));
            }
        }
    }
}

void restoreBevel(const juce::Image &dst, const juce::Image::BitmapData &dstData, int targetSize)
{
    // Subtle crisp metallic bevel restoration on opaque pixels after fractional downscaling.
    const juce::Image copy = dst.createCopy();
    const juce::Image::BitmapData orig(copy, juce::Image::BitmapData::readOnly);
    constexpr double amount = 0.04;
    for (int y = 1; y < targetSize - 1; ++y)
    {
        for (int x = 1; x < targetSize - 1; ++x)
        {
            const auto c = orig.getPixelColour(x, y);
            if (c.getAlpha() < 250)
                continue;
            const auto l = orig.getPixelColour(x - 1, y);
            const auto r = orig.getPixelColour(x + 1, y);
            const auto u = orig.getPixelColour(x, y - 1);
            const auto d = orig.getPixelColour(x, y + 1);
            auto sharp = [](int cc, int c0, int c1, int c2, int c3) {
                const double avg = 0.25 * static_cast<double>(c0 + c1 + c2 + c3);
                const double v = static_cast<double>(cc) + amount * (static_cast<double>(cc) - avg);
                return static_cast<juce::uint8>(std::clamp(std::lround(v), 0L, 255L));
            };
            dstData.setPixelColour(
                x, y,
                juce::Colour::fromRGBA(
                    sharp(c.getRed(), l.getRed(), r.getRed(), u.getRed(), d.getRed()),
                    sharp(c.getGreen(), l.getGreen(), r.getGreen(), u.getGreen(), d.getGreen()),
                    sharp(c.getBlue(), l.getBlue(), r.getBlue(), u.getBlue(), d.getBlue()), c.getAlpha()));
        }
    }
}
} // namespace

juce::Image lanczosResize(const juce::Image &source, int targetSize)
{
    if (!source.isValid() || targetSize <= 0 || source.getWidth() <= 0 || source.getHeight() <= 0)
        return {};
    const int srcW = source.getWidth();
    const int srcH = source.getHeight();
    const juce::Image::BitmapData srcData(source, juce::Image::BitmapData::readOnly);
    const auto rows = filterRows(srcData, srcW, srcH, targetSize);

    juce::Image dst(juce::Image::ARGB, targetSize, targetSize, true, juce::SoftwareImageType{});
    const juce::Image::BitmapData dstData(dst, juce::Image::BitmapData::writeOnly);
    filterColumns(rows, dstData, srcH, targetSize);
    if (targetSize < srcW && targetSize > 4)
        restoreBevel(dst, dstData, targetSize);
    return dst;
}
} // namespace spaceit::ui::skin
