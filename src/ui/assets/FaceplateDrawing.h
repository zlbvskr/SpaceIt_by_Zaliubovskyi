// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (c) 2026 Roman Zaliubovskyi

#pragma once

#include "AssetCache.h"
#include "../EngravingRenderer.h"

#include <array>
#include <cstdint>

namespace spaceit::ui::skin
{
inline constexpr int panelWidth = 1280, panelHeight = 720;
inline constexpr int woodWidth = 69, frameTop = 20, frameBottom = panelHeight - frameTop;
inline constexpr int chamfer = 14, screwInset = chamfer + 8 + 12;
inline constexpr std::array<juce::Point<float>, 4> screwCentres{
    {{woodWidth + screwInset, frameTop + screwInset},
     {panelWidth - woodWidth - screwInset, frameTop + screwInset},
     {woodWidth + screwInset, frameBottom - screwInset},
     {panelWidth - woodWidth - screwInset, frameBottom - screwInset}}};

void drawCabinet(juce::Graphics &, const AssetCache &);
void drawKnobShadow(juce::Graphics &, juce::Point<float> centre, const AssetCache &, int diameter);
void drawToggleShadow(juce::Graphics &, juce::Point<float> centre, const AssetCache &, float position);

struct PushGeometry
{
    float diameter;
    float pressProgress;
};

struct KnobAppearance
{
    int diameter;
    float position;
    bool focused;
    bool hovered{};
    bool dimmed{};
    bool drawShadow = true;
    const juce::Image *spriteOverride{};
};

struct LensAppearance
{
    float diameter;
    float glowLevel;
};

void drawPushShadow(juce::Graphics &, juce::Point<float> centre, const AssetCache &, PushGeometry);
[[nodiscard]] juce::Image lanczosResize(const juce::Image &source, int targetSize);
void drawKnob(juce::Graphics &, juce::Point<float> centre, const AssetCache &, const KnobAppearance &);
void drawToggle(juce::Graphics &, juce::Point<float> centre, const AssetCache &, float position, bool focused,
                bool hovered = false, bool drawShadow = true);
void drawPush(juce::Graphics &, juce::Point<float> centre, const AssetCache &, PushGeometry, bool focused,
              bool hovered = false, bool drawShadow = true);
void drawLens(juce::Graphics &, juce::Point<float> centre, LensAppearance);
void drawFocusRing(juce::Graphics &, juce::Point<float> centre, float diameter);
void drawFocusRect(juce::Graphics &, juce::Rectangle<float> bounds, float cornerRadius);
void engraveRule(juce::Graphics &, const EngravingRenderer &, std::uint64_t stableId,
                 juce::Rectangle<float> bounds);
juce::String typefaceNotice();
juce::String signatureTypefaceNotice();
} // namespace spaceit::ui::skin
