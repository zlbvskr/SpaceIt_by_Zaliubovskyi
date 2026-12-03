// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (c) 2026 Roman Zaliubovskyi

#include "EngravingRenderer.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace spaceit::ui::skin
{
namespace
{
juce::PixelARGB premultiply(std::array<std::uint8_t, 3> channels, float alpha) noexcept
{
    const auto [r, g, b] = channels;
    const auto a = static_cast<std::uint8_t>(std::clamp(std::lround(alpha * 255.0f), 0L, 255L));
    if (a == 0)
        return {};
    const auto scale = static_cast<float>(a) / 255.0f;
    const auto pr = static_cast<std::uint8_t>(
        std::clamp(std::lround(static_cast<float>(r) * scale), 0L, static_cast<long>(a)));
    const auto pg = static_cast<std::uint8_t>(
        std::clamp(std::lround(static_cast<float>(g) * scale), 0L, static_cast<long>(a)));
    const auto pb = static_cast<std::uint8_t>(
        std::clamp(std::lround(static_cast<float>(b) * scale), 0L, static_cast<long>(a)));
    juce::PixelARGB pixel;
    pixel.setARGB(a, pr, pg, pb);
    return pixel;
}

struct EngravingMaterial
{
    bool signature;
    bool enamel;
    bool enamelPressed;
    bool fineLabel;
    int scale;

    [[nodiscard]] float sharpenCoverage(float raw) const noexcept
    {
        if (signature)
        {
            if (raw <= 0.16f)
                return raw;
            return 0.16f + 0.84f * std::pow((raw - 0.16f) / 0.84f, scale == 1 ? 0.65f : 0.82f);
        }
        if (raw <= 0.20f)
            return raw;
        const float gamma = (scale == 1) ? ((fineLabel || enamel) ? 0.25f : 0.42f) : 0.72f;
        return 0.20f + 0.80f * std::pow((raw - 0.20f) / 0.80f, gamma);
    }
};

struct PixelColour
{
    float red{};
    float green{};
    float blue{};
    float alpha{};

    [[nodiscard]] juce::PixelARGB encoded() const noexcept
    {
        const auto byte = [](float value) {
            return static_cast<std::uint8_t>(std::clamp(std::lround(value), 0L, 255L));
        };
        return premultiply({byte(red), byte(green), byte(blue)}, alpha);
    }
};

struct LetteringRelief
{
    float coverage;
    float edge;
    float wall;
    float body;
};

PixelColour enamelColour(const LetteringRelief &relief, bool pressed) noexcept
{
    const auto coverage = relief.coverage;
    const auto edge = relief.edge;
    const auto wall = relief.wall;
    const float groove = 0.86f * wall;
    const float fill = pressed ? 0.99f * coverage : 0.96f * coverage;
    const float lip = 0.36f * edge;
    const float opacity = std::clamp(fill + lip * (1.0f - fill), 0.0f, 1.0f);
    if (opacity <= 0.0f)
        return {};
    const float rim = pressed ? (1.0f - 0.32f * groove) : (1.0f - 0.82f * groove);
    const float red = (pressed ? 236.0f : 204.0f) * rim;
    const float green = (pressed ? 200.0f : 162.0f) * rim;
    const float blue = (pressed ? 126.0f : 84.0f) * rim;
    return {(red * fill + 245.0f * lip * (1.0f - fill)) / opacity,
            (green * fill + 224.0f * lip * (1.0f - fill)) / opacity,
            (blue * fill + 168.0f * lip * (1.0f - fill)) / opacity, opacity};
}

PixelColour graphiteColour(const LetteringRelief &relief, const EngravingMaterial &material) noexcept
{
    const auto edge = relief.edge;
    const auto wall = relief.wall;
    const auto body = relief.body;
    // Lower contrast and coverage keep fine glyphs legible without bright halos.
    const float floorAlpha = material.signature ? 0.48f : 0.70f;
    const float wallAlpha = material.signature ? 0.64f : 0.88f;
    const float highlightAlpha =
        material.signature ? 0.46f : ((material.fineLabel && material.scale == 1) ? 0.34f : 0.78f);
    const float cut = wall * wallAlpha + body * floorAlpha;
    const float lip = highlightAlpha * edge;
    const float opacity = std::clamp(cut + lip * (1.0f - cut), 0.0f, 1.0f);
    if (opacity <= 0.0f)
        return {};
    const float floorRgb = material.signature ? 5.0f : 1.0f;
    const float red = wall * 12.0f + body * floorRgb;
    const float green = wall * 13.0f + body * floorRgb;
    const float blue = wall * 15.0f + body * (floorRgb + 2.0f);
    const float weight = wall + body;
    const float normalRed = weight > 0.0f ? red / weight : 0.0f;
    const float normalGreen = weight > 0.0f ? green / weight : 0.0f;
    const float normalBlue = weight > 0.0f ? blue / weight : 0.0f;
    return {(normalRed * cut + 246.0f * lip * (1.0f - cut)) / opacity,
            (normalGreen * cut + 248.0f * lip * (1.0f - cut)) / opacity,
            (normalBlue * cut + 250.0f * lip * (1.0f - cut)) / opacity, opacity};
}

void renderBitmap(const juce::Image &mask, juce::Image &output, const EngravingMaterial &material)
{
    const auto width = mask.getWidth();
    const auto height = mask.getHeight();
    const juce::Image::BitmapData src(mask, juce::Image::BitmapData::readOnly);
    juce::Image::BitmapData dst(output, juce::Image::BitmapData::writeOnly);
    const auto coverage = [&](int x, int y) noexcept {
        if (x < 0 || x >= width || y < 0 || y >= height)
            return 0.0f;
        return material.sharpenCoverage(static_cast<float>(*src.getPixelPointer(x, y)) / 255.0f);
    };
    for (int y = 0; y < height; ++y)
    {
        for (int x = 0; x < width; ++x)
        {
            const float cov = coverage(x, y);
            const float covUpperLeft = coverage(x - material.scale, y - material.scale);
            const float edge = std::clamp((1.0f - cov) * covUpperLeft, 0.0f, 1.0f);
            const float wall = std::clamp(cov * (1.0f - covUpperLeft), 0.0f, 1.0f);
            const float body = std::clamp(cov - wall, 0.0f, 1.0f);
            const LetteringRelief relief{.coverage = cov, .edge = edge, .wall = wall, .body = body};
            const auto pixel = material.enamel ? enamelColour(relief, material.enamelPressed)
                                               : graphiteColour(relief, material);
            *reinterpret_cast<juce::PixelARGB *>(dst.getPixelPointer(x, y)) = pixel.encoded();
        }
    }
}
} // namespace

juce::Image EngravingRenderer::rasterizePath(const juce::Path &path, int scaleBucket, EngravingStyle style,
                                             juce::Rectangle<int> &pixelBoundsOut)
{
    const int d = std::clamp(scaleBucket, 1, 2);
    const auto rawBounds = path.getBounds();
    if (rawBounds.isEmpty())
    {
        pixelBoundsOut = {};
        return {};
    }

    const int pad = 3 * d;
    const int left = static_cast<int>(std::floor(rawBounds.getX() * static_cast<float>(d))) - pad;
    const int top = static_cast<int>(std::floor(rawBounds.getY() * static_cast<float>(d))) - pad;
    const int right = static_cast<int>(std::ceil(rawBounds.getRight() * static_cast<float>(d))) + pad;
    const int bottom = static_cast<int>(std::ceil(rawBounds.getBottom() * static_cast<float>(d))) + pad;
    const int width = std::max(1, right - left);
    const int height = std::max(1, bottom - top);
    pixelBoundsOut = {left, top, width, height};

    juce::Image mask(juce::Image::SingleChannel, width, height, true, juce::SoftwareImageType{});
    {
        juce::Graphics mg(mask);
        mg.setColour(juce::Colours::white);
        mg.fillPath(path, juce::AffineTransform::scale(static_cast<float>(d))
                              .translated(static_cast<float>(-left), static_cast<float>(-top)));
    }

    juce::Image output(juce::Image::ARGB, width, height, true, juce::SoftwareImageType{});
    const bool signature = style == EngravingStyle::signature;
    const bool enamel = style == EngravingStyle::enamelChampagne || style == EngravingStyle::enamelPressed;
    renderBitmap(mask, output,
                 {signature, enamel, style == EngravingStyle::enamelPressed,
                  !signature && !enamel && rawBounds.getHeight() <= 13.0f, d});
    return output;
}
} // namespace spaceit::ui::skin
