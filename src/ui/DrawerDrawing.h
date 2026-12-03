// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (c) 2026 Roman Zaliubovskyi

#pragma once

#include "SettingsDrawer.h"

#include "EngravingRenderer.h"
#include "NumberFormatter.h"
#include "assets/FaceplateDrawing.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace spaceit::ui::drawer_detail
{
inline constexpr std::array<int, 5> kUiScaleOptions{{75, 100, 125, 150, 200}};

juce::Image buildSeamlessBrushedPlate(const skin::AssetCache &, juce::Point<int> logicalSize);

inline void paintBrushedPatch(juce::Graphics &g, const juce::Image &parentPlate, juce::Point<int> childOrigin,
                              juce::Rectangle<float> area, float alpha = 1.0f, float shadeDarken = 0.0f)
{
    if (parentPlate.isValid())
    {
        juce::Graphics::ScopedSaveState saved(g);
        g.reduceClipRegion(area.getSmallestIntegerContainer());
        g.setOpacity(alpha);
        // Zero-alloc transform avoids JUCE Graphics::drawImage(..., srcRect) getClippedImage() heap wrapper.
        g.drawImageTransformed(parentPlate, juce::AffineTransform::scale(0.5f, 0.5f)
                                                .translated(-static_cast<float>(childOrigin.x),
                                                            -static_cast<float>(childOrigin.y)));
    }
    else
    {
        g.setColour(juce::Colour{0xffbfc3c7}.withAlpha(alpha));
        g.fillRect(area);
    }

    if (shadeDarken > 0.0f)
    {
        g.setColour(juce::Colour{0xff181a1d}.withAlpha(shadeDarken));
        g.fillRect(area);
    }
}

inline void drawBrushedWellFrame(juce::Graphics &g, const juce::Image &parentPlate,
                                 juce::Point<int> childOrigin, const juce::Path &clipPath,
                                 const juce::FillType &shadeFill, juce::Rectangle<float> bounds,
                                 float cornerRadius, bool hovered, bool focused)
{
    {
        juce::Graphics::ScopedSaveState saved(g);
        g.reduceClipRegion(clipPath);
        paintBrushedPatch(g, parentPlate, childOrigin, bounds, 1.0f, 0.0f);
        g.setFillType(shadeFill);
        g.fillRect(bounds);
    }

    // Recessed dark upper-left lip and restrained steel chamfer highlight at lower-right.
    g.setColour(juce::Colour{0xff3f4348}.withAlpha(0.88f));
    g.drawRoundedRectangle(bounds, cornerRadius, 1.0f);
    g.setColour(juce::Colour{0xfff1f3f4}.withAlpha(hovered ? 0.62f : 0.36f));
    g.drawRoundedRectangle(bounds.reduced(1.0f), std::max(1.0f, cornerRadius - 1.0f), 0.75f);

    if (focused)
        skin::drawFocusRect(g, bounds.expanded(2.0f), cornerRadius + 2.0f);
}
} // namespace spaceit::ui::drawer_detail
