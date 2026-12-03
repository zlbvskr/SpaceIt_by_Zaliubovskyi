// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (c) 2026 Roman Zaliubovskyi

#pragma once

#include "EngravingRenderer.h"
#include "SettingsDrawer.h"
#include "assets/FaceplateDrawing.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace spaceit::ui::panel_detail
{
inline constexpr int width = skin::panelWidth, height = skin::panelHeight;

class EngravedTooltip final : public juce::Component
{
  public:
    explicit EngravedTooltip(const skin::AssetCache &assets) : cache(assets)
    {
        setInterceptsMouseClicks(false, false);
        setAlwaysOnTop(true);
        setVisible(false);
    }

    void show(juce::String text, juce::Point<int> anchor, juce::Rectangle<int> controlBounds = {})
    {
        if (text.isEmpty())
        {
            hide();
            return;
        }
        if (caption != text || lastAnchor != anchor || lastControlBounds != controlBounds)
        {
            caption = std::move(text);
            cachedCaption = caption.toStdString();
            lastAnchor = anchor;
            lastControlBounds = controlBounds;
            const auto font = cache.engraving().makeFont(
                {.font = skin::EngravingFont::cormorant, .height = 13.0f, .tracking = 0.04f});
            juce::GlyphArrangement glyphs;
            glyphs.addLineOfText(font, caption, 0.0f, 0.0f);
            const int plateW = std::clamp(
                static_cast<int>(std::ceil(glyphs.getBoundingBox(0, -1, false).getWidth())) + 24, 120, 480);
            const int plateH = 26;
            constexpr int padLeft = 12;
            constexpr int padTop = 10;
            constexpr int padRight = 16;
            constexpr int padBottom = 18;
            const int w = plateW + padLeft + padRight;
            const int h = plateH + padTop + padBottom;
            const int x = std::clamp(anchor.x - w / 2, skin::woodWidth + 10, width - skin::woodWidth - w - 10);
            int y = anchor.y > 140 ? anchor.y - h + 4 : anchor.y + 18;
            if (!controlBounds.isEmpty() && controlBounds.getHeight() <= 40 && controlBounds.getY() > 140)
                y = controlBounds.getY() - h;
            setBounds(x, std::clamp(y, 18, height - h - 18), w, h);
            rebuildShadow(juce::Rectangle<int>{padLeft, padTop, plateW, plateH}.toFloat(), {w, h});
        }
        if (!isVisible())
            setVisible(true);
        repaint();
    }

    void hide()
    {
        if (isVisible())
            setVisible(false);
    }

    void paint(juce::Graphics &g) override
    {
        if (shadowImage.isValid())
            g.drawImageAt(shadowImage, 0, 0);

        const auto plate = juce::Rectangle<float>{12.0f, 10.0f, static_cast<float>(getWidth() - 28),
                                                  static_cast<float>(getHeight() - 28)};
        {
            juce::Graphics::ScopedSaveState saved(g);
            juce::Path clip;
            clip.addRoundedRectangle(plate, 4.0f);
            g.reduceClipRegion(clip);
            g.setColour(juce::Colour{0xffc6c9cc});
            g.fillRect(plate);
            const auto &cabinet = cache.image(skin::Asset::cabinet);
            if (cabinet.isValid())
            {
                g.setOpacity(0.92f);
                for (int px = static_cast<int>(plate.getX()); px < static_cast<int>(plate.getRight());
                     px += 256)
                    g.drawImage(cabinet, px, static_cast<int>(plate.getY()), 256,
                                static_cast<int>(plate.getHeight()) + 2, 760, 629, 384, 52);
                g.setOpacity(1.0f);
            }
        }
        g.setColour(juce::Colour{0xff595c60});
        g.drawRoundedRectangle(plate, 4.0f, 0.9f);
        g.setColour(juce::Colour{0xfff1f3f4}.withAlpha(0.75f));
        g.drawRoundedRectangle(plate.reduced(1.0f), 3.0f, 0.7f);
        cache.engraving().drawText(g, cachedCaption, plate.getCentre(), {.size = 12.5f, .tracking = 0.04f});
    }

    [[nodiscard]] const juce::String &text() const noexcept { return caption; }

  private:
    struct ShadowLayer
    {
        juce::Point<float> offset;
        float sigma;
        float alpha;
    };

    struct ShadowKernel
    {
        int radius;
        std::vector<float> weights;
    };

    static ShadowKernel makeKernel(float sigma)
    {
        const int radius = std::max(1, static_cast<int>(std::ceil(sigma * 2.5f)));
        std::vector<float> weights(2 * static_cast<std::size_t>(radius) + 1);
        float sum = 0.0f;
        int distance = -radius;
        for (auto &weight : weights)
        {
            weight = std::exp(-0.5f * static_cast<float>(distance * distance) / (sigma * sigma));
            sum += weight;
            ++distance;
        }
        for (auto &weight : weights)
            weight /= sum;
        return {radius, std::move(weights)};
    }

    static std::size_t index(juce::Point<int> position, int width) noexcept
    {
        return static_cast<std::size_t>(position.y) * static_cast<std::size_t>(width) +
               static_cast<std::size_t>(position.x);
    }

    static std::vector<float> blurHorizontally(const juce::Image::BitmapData &src, const ShadowKernel &kernel)
    {
        const int w = src.width;
        const int h = src.height;
        std::vector<float> blurred(static_cast<std::size_t>(w) * static_cast<std::size_t>(h));
        for (int y = 0; y < h; ++y)
        {
            for (int x = 0; x < w; ++x)
            {
                float acc = 0.0f;
                int distance = -kernel.radius;
                for (const auto weight : kernel.weights)
                {
                    const int sx = std::clamp(x + distance, 0, w - 1);
                    acc += (static_cast<float>(*src.getPixelPointer(sx, y)) / 255.0f) * weight;
                    ++distance;
                }
                blurred[index({x, y}, w)] = acc;
            }
        }
        return blurred;
    }

    static std::vector<float> blurVertically(const std::vector<float> &horizontal, juce::Point<int> size,
                                             const ShadowKernel &kernel, float alpha)
    {
        const auto [w, h] = size;
        std::vector<float> blurred(horizontal.size());
        for (int y = 0; y < h; ++y)
        {
            for (int x = 0; x < w; ++x)
            {
                float acc = 0.0f;
                int distance = -kernel.radius;
                for (const auto weight : kernel.weights)
                {
                    const int sy = std::clamp(y + distance, 0, h - 1);
                    acc += horizontal[index({x, sy}, w)] * weight;
                    ++distance;
                }
                blurred[index({x, y}, w)] = acc * alpha;
            }
        }
        return blurred;
    }

    void compositeShadow(const std::vector<float> &blurred)
    {
        juce::Image::BitmapData dst(shadowImage, juce::Image::BitmapData::readWrite);
        for (int y = 0; y < dst.height; ++y)
        {
            for (int x = 0; x < dst.width; ++x)
            {
                auto *px = reinterpret_cast<juce::PixelARGB *>(dst.getPixelPointer(x, y));
                const float prevA = static_cast<float>(px->getAlpha()) / 255.0f;
                const float layerA = std::clamp(blurred[index({x, y}, dst.width)], 0.0f, 1.0f);
                const float outA = std::clamp(prevA + layerA * (1.0f - prevA), 0.0f, 1.0f);
                const auto aByte = static_cast<std::uint8_t>(std::lround(outA * 255.0f));
                px->setARGB(aByte, static_cast<std::uint8_t>((35U * aByte) / 255U),
                            static_cast<std::uint8_t>((38U * aByte) / 255U),
                            static_cast<std::uint8_t>((42U * aByte) / 255U));
            }
        }
    }

    void addShadowLayer(const juce::Rectangle<float> &plate, juce::Point<int> size, const ShadowLayer &layer)
    {
        juce::Image mask(juce::Image::SingleChannel, size.x, size.y, true, juce::SoftwareImageType{});
        {
            juce::Graphics graphics(mask);
            graphics.setColour(juce::Colours::white);
            graphics.fillRoundedRectangle(plate.translated(layer.offset.x, layer.offset.y), 4.0f);
        }
        const auto kernel = makeKernel(layer.sigma);
        const juce::Image::BitmapData src(mask, juce::Image::BitmapData::readOnly);
        const auto horizontal = blurHorizontally(src, kernel);
        compositeShadow(blurVertically(horizontal, size, kernel, layer.alpha));
    }

    void rebuildShadow(const juce::Rectangle<float> &plate, juce::Point<int> size)
    {
        if (shadowImage.isValid() && shadowImage.getWidth() == size.x && shadowImage.getHeight() == size.y)
            return;

        shadowImage = juce::Image(juce::Image::ARGB, size.x, size.y, true, juce::SoftwareImageType{});
        addShadowLayer(plate, size, {.offset = {0.0f, 0.0f}, .sigma = 4.2f, .alpha = 0.14f});
        addShadowLayer(plate, size, {.offset = {1.8f, 3.0f}, .sigma = 2.0f, .alpha = 0.28f});
        addShadowLayer(plate, size, {.offset = {0.4f, 0.7f}, .sigma = 0.7f, .alpha = 0.44f});
    }

    const skin::AssetCache &cache;
    juce::String caption;
    std::string cachedCaption;
    juce::Point<int> lastAnchor{-1, -1};
    juce::Rectangle<int> lastControlBounds;
    juce::Image shadowImage;
};
} // namespace spaceit::ui::panel_detail
