// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (c) 2026 Roman Zaliubovskyi

#include "FaceplateDrawing.h"

#include <SpaceItSkinData.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

namespace spaceit::ui::skin
{
namespace
{
const juce::Colour platinum{0xffbfc3c7}, graphite{0xff292a2c}, silver{0xffedf0f1};
constexpr float sweep = 5.0f * std::numbers::pi_v<float> / 3.0f;
constexpr float knobSpriteRatio = 1000.0f / 932.0f;

void paintImage(juce::Graphics &g, const juce::Image &image, juce::Rectangle<float> area)
{
    if (!area.isEmpty() && image.isValid())
        g.drawImageTransformed(
            image, juce::AffineTransform::scale(area.getWidth() / static_cast<float>(image.getWidth()),
                                                area.getHeight() / static_cast<float>(image.getHeight()))
                       .translated(area.getX(), area.getY()));
}

void sprite(juce::Graphics &g, const AssetCache &cache, Asset asset, juce::Point<float> anchor,
            juce::Point<float> size, juce::Point<float> fraction = {0.5f, 0.5f})
{
    paintImage(g, cache.image(asset),
               {anchor.x - fraction.x * size.x, anchor.y - fraction.y * size.y, size.x, size.y});
}

struct ShadowAppearance
{
    float scale = 1.0f;
    float opacity = 1.0f;
};

void drawSpriteShadow(juce::Graphics &g, const ShadowSprite &shadow, juce::Point<float> spriteTopLeft,
                      ShadowAppearance appearance = {})
{
    const auto [scale, opacity] = appearance;
    if (!shadow.image.isValid() || opacity <= 0.0f)
        return;
    const float w = shadow.logicalWidth * scale;
    const float h = shadow.logicalHeight * scale;
    const float ox = shadow.spriteOriginX * scale;
    const float oy = shadow.spriteOriginY * scale;
    g.setOpacity(std::clamp(opacity, 0.0f, 1.0f));
    paintImage(g, shadow.image, {spriteTopLeft.x - ox, spriteTopLeft.y - oy, w, h});
    g.setOpacity(1.0f);
}

struct DialMarks
{
    struct Layout
    {
        std::uint64_t id;
        int size;
        int outerDiameter;
        int steps;
    };

    explicit DialMarks(Layout layout) : stableId(layout.id)
    {
        const auto size = layout.size;
        const auto outerDiameter = layout.outerDiameter;
        const auto steps = layout.steps;
        const auto radius = 0.5f * static_cast<float>(outerDiameter);
        for (int i = 0; i <= steps; ++i)
        {
            const auto length = (i % 5 == 0 ? 9.0f : 4.0f) * (size == 180 ? 1.0f : 0.62f);
            const auto angle = sweep * (static_cast<float>(i) / static_cast<float>(steps) - 0.5f);
            juce::Path mark;
            mark.addRectangle(i % 5 == 0 ? -0.7f : -0.44f, -radius, i % 5 == 0 ? 1.4f : 0.88f, length);
            ticks.addPath(mark, juce::AffineTransform::rotation(angle));
        }
        const auto diameter = static_cast<float>(size);
        const auto pointerWidth = std::max(2.4f, diameter * 0.025f);
        pointer.addRoundedRectangle(-pointerWidth * 0.5f, -diameter * 0.405f, pointerWidth, diameter * 0.305f,
                                    0.55f);
    }

    std::uint64_t stableId;
    juce::Path ticks, pointer;
};

const DialMarks &dialMarksFor(int diameter)
{
    if (diameter == 180)
    {
        static const DialMarks hero({.id = 0x4b4e01ULL, .size = 180, .outerDiameter = 230, .steps = 50});
        return hero;
    }
    if (diameter == 84)
    {
        static const DialMarks standard({.id = 0x4b4e02ULL, .size = 84, .outerDiameter = 130, .steps = 30});
        return standard;
    }
    if (diameter == 70)
    {
        static const DialMarks advanced({.id = 0x4b4e03ULL, .size = 70, .outerDiameter = 96, .steps = 30});
        return advanced;
    }
    static const DialMarks mini({.id = 0x4b4e04ULL, .size = 44, .outerDiameter = 65, .steps = 10});
    return mini;
}

const juce::Path &focusRing()
{
    static const juce::Path path = [] {
        juce::Path ring;
        ring.setUsingNonZeroWinding(false);
        ring.addEllipse(-0.5f, -0.5f, 1.0f, 1.0f);
        ring.addEllipse(-0.472f, -0.472f, 0.944f, 0.944f);
        return ring;
    }();
    return path;
}

} // namespace

void drawFocusRing(juce::Graphics &g, juce::Point<float> centre, float diameter)
{
    const auto transform = juce::AffineTransform::scale(diameter).translated(centre.x, centre.y);
    g.setColour(graphite.withAlpha(0.78f));
    g.fillPath(focusRing(), transform);
    g.setColour(silver.withAlpha(0.92f));
    g.fillPath(focusRing(), transform.translated(0.0f, 1.0f));
}

void drawFocusRect(juce::Graphics &g, juce::Rectangle<float> bounds, float cornerRadius)
{
    g.setColour(graphite.withAlpha(0.78f));
    g.drawRoundedRectangle(bounds, cornerRadius, 1.25f);
    g.setColour(silver.withAlpha(0.92f));
    g.drawRoundedRectangle(bounds.reduced(1.0f), std::max(1.0f, cornerRadius - 1.0f), 1.0f);
}

void drawCabinet(juce::Graphics &g, const AssetCache &cache)
{
    const auto &cabinet = cache.image(Asset::cabinet);
    const juce::Rectangle<float> bounds{0, 0, panelWidth, panelHeight};
    if (cabinet.isValid())
    {
        g.setOpacity(1.0f);
        paintImage(g, cabinet, bounds);
    }
    else
    {
        g.setColour(platinum);
        g.fillRect(bounds);
    }
    const auto &screwShadow = cache.shadow(ShadowKind::screw);
    for (std::size_t i = 0; i < screwCentres.size(); ++i)
    {
        const juce::Point<float> topLeft{screwCentres[i].x - 17.0f, screwCentres[i].y - 17.0f};
        drawSpriteShadow(g, screwShadow, topLeft);
        sprite(g, cache, static_cast<Asset>(static_cast<int>(Asset::screwTopLeft) + i), screwCentres[i],
               {34.0f, 34.0f});
    }
}

void drawKnobShadow(juce::Graphics &g, juce::Point<float> centre, const AssetCache &cache, int diameter)
{
    const auto shadowKind = diameter == 180  ? ShadowKind::knobHero
                            : diameter == 84 ? ShadowKind::knobStandard
                            : diameter == 70 ? ShadowKind::knobAdvanced
                                             : ShadowKind::knobMini;
    const auto canvas = static_cast<float>(diameter) * knobSpriteRatio;
    const juce::Point<float> topLeft{centre.x - canvas * 0.5f, centre.y - canvas * 0.5f};
    drawSpriteShadow(g, cache.shadow(shadowKind), topLeft);
}

void drawKnob(juce::Graphics &g, juce::Point<float> centre, const AssetCache &cache,
              const KnobAppearance &appearance)
{
    const auto &[diameter, position, focused, hovered, dimmed, drawShadow, spriteOverride] = appearance;
    const auto body = diameter == 180  ? Asset::knobHero
                      : diameter == 44 ? Asset::knobMini
                                       : Asset::knobStandard;
    const auto &marks = dialMarksFor(diameter);

    cache.engraving().drawCachedPath(g, marks.stableId, marks.ticks, centre);
    g.setOpacity(1.0f);

    const auto size = static_cast<float>(diameter);
    const auto canvas = size * knobSpriteRatio;

    if (drawShadow)
        drawKnobShadow(g, centre, cache, diameter);

    const auto &spriteImg =
        (spriteOverride != nullptr && spriteOverride->isValid()) ? *spriteOverride : cache.image(body);
    if (spriteImg.isValid())
        paintImage(g, spriteImg, {centre.x - 0.5f * canvas, centre.y - 0.5f * canvas, canvas, canvas});
    else
    {
        g.setColour(platinum.darker());
        g.fillEllipse(juce::Rectangle<float>{size, size}.withCentre(centre));
    }

    if (hovered)
    {
        g.setColour(silver.withAlpha(0.18f));
        g.drawEllipse(juce::Rectangle<float>{size - 2.0f, size - 2.0f}.withCentre(centre), 1.0f);
    }

    if (dimmed)
    {
        g.setColour(juce::Colour{0xff1f2124}.withAlpha(0.32f));
        g.fillEllipse(juce::Rectangle<float>{size * 0.96f, size * 0.96f}.withCentre(centre));
    }

    // Pointer pivots at the exact concentric center of the scale ring and cap,
    // with upper-left diagonal key light producing a lower-right rim highlight.
    const auto angle = sweep * (juce::jlimit(0.0f, 1.0f, position) - 0.5f);
    const auto transform = juce::AffineTransform::rotation(angle).translated(centre.x, centre.y);
    g.setColour(silver.withAlpha(dimmed ? 0.25f : 0.60f));
    g.fillPath(marks.pointer, transform.translated(0.65f, 0.65f));
    g.setColour(dimmed ? juce::Colour{0xff303235} : juce::Colour{0xff0c0d0f});
    g.fillPath(marks.pointer, transform);

    if (focused)
        drawFocusRing(g, centre, size + 7.0f);
}

void drawToggleShadow(juce::Graphics &g, juce::Point<float> centre, const AssetCache &cache, float position)
{
    constexpr float canvasHeight = 79.0f * (153.0f / 127.0f);
    constexpr juce::Point<float> size{canvasHeight * (108.0f / 153.0f), canvasHeight};
    constexpr juce::Point<float> pivot{338.0f / 672.0f, 515.0f / 951.0f};
    const auto clamped = juce::jlimit(0.0f, 1.0f, position);
    const float overshootShift = (position - clamped) * 4.0f;
    const auto mount = centre + juce::Point<float>{0.0f, (pivot.y - 0.5f) * size.y + overshootShift};
    const juce::Point<float> topLeft{mount.x - pivot.x * size.x, mount.y - pivot.y * size.y};

    if (clamped < 1.0f)
        drawSpriteShadow(g, cache.shadow(ShadowKind::toggleUp), topLeft, {.opacity = 1.0f - clamped});
    if (clamped > 0.0f)
        drawSpriteShadow(g, cache.shadow(ShadowKind::toggleDown), topLeft, {.opacity = clamped});
}

void drawToggle(juce::Graphics &g, juce::Point<float> centre, const AssetCache &cache, float position,
                bool focused, bool hovered, bool drawShadow)
{
    constexpr float canvasHeight = 79.0f * (153.0f / 127.0f);
    constexpr juce::Point<float> size{canvasHeight * (108.0f / 153.0f), canvasHeight};
    constexpr juce::Point<float> pivot{338.0f / 672.0f, 515.0f / 951.0f};
    const auto clamped = juce::jlimit(0.0f, 1.0f, position);
    // Subtle overshoot motion shifts the visual lever tip cleanly within 3% without clipping.
    const float overshootShift = (position - clamped) * 4.0f;
    const auto mount = centre + juce::Point<float>{0.0f, (pivot.y - 0.5f) * size.y + overshootShift};

    if (drawShadow)
        drawToggleShadow(g, centre, cache, position);

    g.setOpacity(1.0f);
    if (clamped < 1.0f)
        sprite(g, cache, Asset::toggleUp, mount, size, pivot);
    if (clamped > 0.0f)
    {
        g.setOpacity(clamped);
        sprite(g, cache, Asset::toggleDown, mount, size, pivot);
        g.setOpacity(1.0f);
    }

    if (hovered)
    {
        g.setColour(silver.withAlpha(0.24f));
        g.drawEllipse(juce::Rectangle<float>{50.0f, 50.0f}.withCentre(centre), 1.0f);
    }
    if (focused)
        drawFocusRing(g, centre, 52.0f);
}

void drawPushShadow(juce::Graphics &g, juce::Point<float> centre, const AssetCache &cache,
                    PushGeometry geometry)
{
    const auto [diameter, pressProgress] = geometry;
    const float p = juce::jlimit(0.0f, 1.0f, pressProgress);
    const float scale = 1.0f - 0.03f * p;
    const juce::Point<float> displacedCentre{centre.x, centre.y + 1.5f * p};
    const float visibleDiameter = diameter * scale;
    const float canvas = visibleDiameter * (60.0f / 58.0f);
    const juce::Point<float> topLeft{displacedCentre.x - canvas * 0.5f, displacedCentre.y - canvas * 0.5f};

    const float shadowScale = (diameter / 67.0f) * (1.0f - 0.14f * p);
    drawSpriteShadow(g, cache.shadow(ShadowKind::push), topLeft,
                     {.scale = shadowScale, .opacity = 1.0f - 0.12f * p});
}

void drawPush(juce::Graphics &g, juce::Point<float> centre, const AssetCache &cache, PushGeometry geometry,
              bool focused, bool hovered, bool drawShadow)
{
    const auto [diameter, pressProgress] = geometry;
    const float p = juce::jlimit(0.0f, 1.0f, pressProgress);
    const float scale = 1.0f - 0.03f * p;
    const juce::Point<float> displacedCentre{centre.x, centre.y + 1.5f * p};
    const float visibleDiameter = diameter * scale;
    const float canvas = visibleDiameter * (60.0f / 58.0f);

    if (drawShadow)
        drawPushShadow(g, centre, cache, geometry);

    g.setOpacity(1.0f);
    sprite(g, cache, Asset::push, displacedCentre, {canvas, canvas});

    if (p > 0.0f)
    {
        g.setColour(graphite.withAlpha(0.26f * p));
        g.fillEllipse(juce::Rectangle<float>{visibleDiameter * 0.90f, visibleDiameter * 0.90f}.withCentre(
            displacedCentre));
    }
    if (hovered && p < 0.5f)
    {
        g.setColour(silver.withAlpha(0.22f));
        g.drawEllipse(juce::Rectangle<float>{visibleDiameter * 0.92f, visibleDiameter * 0.92f}.withCentre(
                          displacedCentre),
                      1.0f);
    }
    if (focused)
        drawFocusRing(g, centre, diameter + 7.0f);
}

void drawLens(juce::Graphics &g, juce::Point<float> centre, LensAppearance appearance)
{
    const auto [diameter, glowLevel] = appearance;
    const float glow = juce::jlimit(0.0f, 1.0f, glowLevel);
    const auto circle = [&](float r, juce::Colour colour) {
        g.setColour(colour);
        g.fillEllipse(centre.x - r, centre.y - r, r * 2.0f, r * 2.0f);
    };

    const float outerR = diameter * 0.5f;
    // Outer bezel wall, polished bevel rim, dark inner collar.
    circle(outerR, juce::Colour{0xff403d39});
    circle(outerR * 0.885f, juce::Colour{0xffded8d0});
    circle(outerR * 0.740f, juce::Colour{0xff3f362c});

    const float domeR = outerR * 0.640f;
    const auto offBase = juce::Colour{0xff403a33};
    const auto onBase = juce::Colour{0xffd4ab67};
    const auto domeColour = offBase.interpolatedWith(onBase, glow);

    // Illumination stays strictly inside the lens glass dome with zero allocations.
    circle(domeR, domeColour);
    if (glow > 0.01f)
    {
        g.setColour(juce::Colour{0xffe8ba6b}.withAlpha(0.68f * glow));
        g.fillEllipse(centre.x - domeR * 0.88f, centre.y - domeR * 0.88f, domeR * 1.52f, domeR * 1.52f);
        g.setColour(juce::Colour{0xffffeab8}.withAlpha(0.88f * glow));
        g.fillEllipse(centre.x - domeR * 0.64f, centre.y - domeR * 0.64f, domeR * 0.96f, domeR * 0.96f);
    }

    // Crisp upper-left glass specular glint.
    const auto glintOff = juce::Colour{0xff72695b};
    const auto glintOn = juce::Colour{0xffffe7b3};
    g.setColour(glintOff.interpolatedWith(glintOn, glow).withAlpha(0.85f));
    g.fillEllipse(centre.x - domeR * 0.70f, centre.y - domeR * 0.74f, domeR * 0.88f, domeR * 0.62f);
}

void engraveRule(juce::Graphics &g, const EngravingRenderer &engraving, std::uint64_t stableId,
                 juce::Rectangle<float> bounds)
{
    if (engraving.drawCachedPathIfPresent(g, stableId))
        return;
    juce::Path path;
    path.addRectangle(bounds);
    engraving.drawCachedPath(g, stableId, path);
}

juce::String typefaceNotice()
{
    return juce::String::fromUTF8(SpaceItSkin::OFL_txt, SpaceItSkin::OFL_txtSize);
}

juce::String signatureTypefaceNotice()
{
    return juce::String::fromUTF8(SpaceItSkin::PinyonScriptOFL_txt, SpaceItSkin::PinyonScriptOFL_txtSize);
}

} // namespace spaceit::ui::skin
