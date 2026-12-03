// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (c) 2026 Roman Zaliubovskyi

#include "EngravingRenderer.h"

#include <SpaceItSkinData.h>

#include <algorithm>
#include <cmath>
#include <list>
#include <string>
#include <unordered_map>

namespace spaceit::ui::skin
{
namespace
{
template <typename Text> struct Key
{
    Text text;
    std::uint64_t pathId{};
    int font{};
    int sizeTenths{};
    int trackingTenths{};
    int scaleBucket{1};
    int style{};
};

using CacheKey = Key<std::string>;
using CacheKeyView = Key<std::string_view>;

struct TransparentHash
{
    using is_transparent = void;

    template <typename Text> std::size_t operator()(const Key<Text> &k) const noexcept
    {
        auto h = std::hash<std::string_view>{}(k.text);
        const auto mix = [&](std::size_t v) noexcept { h ^= v + 0x9e3779b97f4a7c15ULL + (h << 6) + (h >> 2); };
        mix(static_cast<std::size_t>(k.pathId));
        mix(static_cast<std::size_t>(k.font));
        mix(static_cast<std::size_t>(k.sizeTenths));
        mix(static_cast<std::size_t>(k.trackingTenths));
        mix(static_cast<std::size_t>(k.scaleBucket));
        mix(static_cast<std::size_t>(k.style));
        return h;
    }
};

struct TransparentEqual
{
    using is_transparent = void;

    template <typename Left, typename Right>
    bool operator()(const Key<Left> &a, const Key<Right> &b) const noexcept
    {
        return a.pathId == b.pathId && a.font == b.font && a.sizeTenths == b.sizeTenths &&
               a.trackingTenths == b.trackingTenths && a.scaleBucket == b.scaleBucket && a.style == b.style &&
               a.text == b.text;
    }
};

struct CacheEntry
{
    CacheKey key;
    EngravedSprite sprite;
    std::size_t bytes{};
};

int scaleToBucket(float scale) noexcept
{
    return scale > 1.25f ? 2 : 1;
}

void drawSpriteAt(juce::Graphics &g, const EngravedSprite &sprite, juce::Point<float> topLeft, float opacity)
{
    if (!sprite.image.isValid() || opacity <= 0.0f)
        return;
    const float invScale = 1.0f / static_cast<float>(sprite.scaleBucket);
    g.setOpacity(std::clamp(opacity, 0.0f, 1.0f));
    g.drawImageTransformed(sprite.image,
                           juce::AffineTransform::scale(invScale).translated(topLeft.x, topLeft.y));
    g.setOpacity(1.0f);
}

} // namespace

struct EngravingRenderer::Cache
{
    const juce::Typeface::Ptr cormorant = juce::Typeface::createSystemTypefaceFor(
        SpaceItSkin::CormorantGaramondLight_ttf, SpaceItSkin::CormorantGaramondLight_ttfSize);
    const juce::Typeface::Ptr pinyon = juce::Typeface::createSystemTypefaceFor(
        SpaceItSkin::PinyonScriptRegular_ttf, SpaceItSkin::PinyonScriptRegular_ttfSize);
    std::list<CacheEntry> lru;
    std::unordered_map<CacheKey, std::list<CacheEntry>::iterator, TransparentHash, TransparentEqual> index;
    std::size_t totalBytes{};

    const EngravedSprite *find(const CacheKeyView &key)
    {
        const auto it = index.find(key);
        if (it == index.end())
            return nullptr;
        lru.splice(lru.begin(), lru, it->second);
        return &it->second->sprite;
    }

    void store(const CacheKeyView &key, const EngravedSprite &sprite)
    {
        const auto bytes = sprite.image.isValid() ? static_cast<std::size_t>(sprite.image.getWidth()) *
                                                        static_cast<std::size_t>(sprite.image.getHeight()) * 4U
                                                  : 0U;
        if (bytes > maxCacheBytes)
            return;
        while (!lru.empty() && totalBytes + bytes > maxCacheBytes)
        {
            const auto &back = lru.back();
            totalBytes -= back.bytes;
            index.erase(back.key);
            lru.pop_back();
        }
        lru.push_front({CacheKey{std::string(key.text), key.pathId, key.font, key.sizeTenths,
                                 key.trackingTenths, key.scaleBucket, key.style},
                        sprite, bytes});
        try
        {
            index.emplace(lru.front().key, lru.begin());
        }
        catch (...)
        {
            lru.pop_front();
            throw;
        }
        totalBytes += bytes;
    }
};

EngravingRenderer::EngravingRenderer() : cache(std::make_unique<Cache>()) {}
EngravingRenderer::~EngravingRenderer() = default;

float EngravingRenderer::physicalScale(const juce::Graphics &g) noexcept
{
    return std::max(1.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
}

juce::Font EngravingRenderer::makeFont(EngravingTypeface typeface) const
{
    const auto [font, height, tracking, tabularFigures] = typeface;
    const auto &face = font == EngravingFont::pinyonScript ? cache->pinyon : cache->cormorant;
    jassert(face != nullptr);
    juce::Font result(juce::FontOptions(face).withHeight(height));
    if (tracking != 0.0f)
        result.setExtraKerningFactor(tracking);
    if (tabularFigures && font == EngravingFont::cormorant)
    {
        result.setFeatureSetting(juce::FontFeatureSetting{juce::FontFeatureTag{"tnum"}, 1});
        result.setFeatureSetting(juce::FontFeatureSetting{juce::FontFeatureTag{"lnum"}, 1});
    }
    return result;
}

juce::Path EngravingRenderer::letteringPath(const juce::String &text, float size, float tracking,
                                            EngravingFont font, bool tabularFigures) const
{
    const auto f =
        makeFont({.font = font, .height = size, .tracking = tracking, .tabularFigures = tabularFigures});
    juce::GlyphArrangement glyphs;
    glyphs.addLineOfText(f, text, 0.0f, 0.0f);
    juce::Path path;
    glyphs.createPath(path);
    return path;
}

EngravedSprite EngravingRenderer::rasterizeSprite(const juce::Path &path, int scaleBucket, EngravingStyle style)
{
    juce::Rectangle<int> bounds;
    auto image = rasterizePath(path, scaleBucket, style, bounds);
    const float invScale = 1.0f / static_cast<float>(scaleBucket);
    return {std::move(image), bounds.getPosition().toFloat() * invScale, path.getBounds(), scaleBucket};
}

EngravedSprite EngravingRenderer::acquireText(std::string_view text, EngravingFont font, float size,
                                              float tracking, float scale, EngravingStyle style) const
{
    const CacheKeyView view{text,
                            0,
                            static_cast<int>(font),
                            static_cast<int>(std::lround(size * 10.0f)),
                            static_cast<int>(std::lround(tracking * 100.0f)),
                            scaleToBucket(scale),
                            static_cast<int>(style)};

    if (const auto *sprite = cache->find(view))
        return *sprite;
    const auto jText = juce::String::fromUTF8(text.data(), static_cast<int>(text.size()));
    const auto path = letteringPath(jText, size, tracking, font, true);
    auto sprite = rasterizeSprite(path, view.scaleBucket, style);
    cache->store(view, sprite);
    return sprite;
}

EngravedSprite EngravingRenderer::acquirePath(std::uint64_t stableId, const juce::Path &path, float scale,
                                              EngravingStyle style) const
{
    const CacheKeyView view{{}, stableId, 0, 0, 0, scaleToBucket(scale), static_cast<int>(style)};
    if (const auto *sprite = cache->find(view))
        return *sprite;
    auto sprite = rasterizeSprite(path, view.scaleBucket, style);
    cache->store(view, sprite);
    return sprite;
}

void EngravingRenderer::drawText(juce::Graphics &g, std::string_view text, juce::Point<float> anchor,
                                 const EngravedTextFormat &format) const
{
    const auto &[size, tracking, opacity, font, style, justification] = format;
    if (opacity <= 0.0f || text.empty())
        return;

    const auto sprite = acquireText(text, font, size, tracking, physicalScale(g), style);
    if (!sprite.image.isValid() || sprite.logicalBounds.isEmpty())
        return;

    float dx = 0.0f;
    if (justification.testFlags(juce::Justification::horizontallyCentred))
        dx = anchor.x - sprite.logicalBounds.getCentreX();
    else if (justification.testFlags(juce::Justification::right))
        dx = anchor.x - sprite.logicalBounds.getRight();
    else
        dx = anchor.x - sprite.logicalBounds.getX();

    float dy = 0.0f;
    if (justification.testFlags(juce::Justification::verticallyCentred))
        dy = anchor.y - sprite.logicalBounds.getCentreY();
    else if (justification.testFlags(juce::Justification::bottom))
        dy = anchor.y - sprite.logicalBounds.getBottom();
    else
        dy = anchor.y - sprite.logicalBounds.getY();

    drawSpriteAt(g, sprite, sprite.originOffset + juce::Point<float>{dx, dy}, opacity);
}

void EngravingRenderer::drawCachedPath(juce::Graphics &g, std::uint64_t stableId, const juce::Path &path,
                                       juce::Point<float> translation, float opacity,
                                       EngravingStyle style) const
{
    if (opacity <= 0.0f || path.isEmpty())
        return;

    const auto sprite = acquirePath(stableId, path, physicalScale(g), style);
    drawSpriteAt(g, sprite, sprite.originOffset + translation, opacity);
}

bool EngravingRenderer::drawCachedPathIfPresent(juce::Graphics &g, std::uint64_t stableId,
                                                juce::Point<float> translation, float opacity,
                                                EngravingStyle style) const
{
    if (opacity <= 0.0f)
        return true;

    const CacheKeyView view{{}, stableId, 0, 0, 0, scaleToBucket(physicalScale(g)), static_cast<int>(style)};
    const auto *sprite = cache->find(view);
    if (sprite == nullptr)
        return false;
    drawSpriteAt(g, *sprite, sprite->originOffset + translation, opacity);
    return true;
}

void EngravingRenderer::clearCache() noexcept
{
    cache->index.clear();
    cache->lru.clear();
    cache->totalBytes = 0;
}
} // namespace spaceit::ui::skin
