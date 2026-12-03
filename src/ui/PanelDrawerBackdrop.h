// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (c) 2026 Roman Zaliubovskyi

#pragma once

#include "EngravingRenderer.h"
#include "SettingsDrawer.h"
#include "assets/FaceplateDrawing.h"
#include <algorithm>
#include <array>
#include <cmath>
#include "PanelTooltip.h"

namespace spaceit::ui::panel_detail
{
class DimBackdrop final : public juce::Component
{
  public:
    static constexpr int backdropLeft = 58;
    static constexpr int backdropTop = 22;
    static constexpr int backdropWidth = 1164;
    static constexpr int backdropHeight = 676;
    static constexpr int shadowMarginLeft = 28;

    DimBackdrop()
    {
        setInterceptsMouseClicks(false, false);
        setBounds(backdropLeft, backdropTop, backdropWidth, backdropHeight);
    }

    struct DrawerPosition
    {
        float progress;
        int leadingPanelX;
    };

    void setDrawerState(DrawerPosition position)
    {
        const float p = std::clamp(position.progress, 0.0f, 1.0f);
        if (p > 0.0f && !leftShadowStrip.isValid())
            buildLeftShadowStrip();
        if (std::abs(p - dimProgress) > 1e-4f || position.leadingPanelX != leadingPanelX)
        {
            dimProgress = p;
            leadingPanelX = position.leadingPanelX;
            repaint();
        }
    }

    void paint(juce::Graphics &g) override
    {
        if (dimProgress <= 0.0f)
            return;

        const int localLeadingX = std::clamp(leadingPanelX - backdropLeft, 0, getWidth());
        // 35% slate dim uniformly over the exposed main faceplate (excluding wood side cheeks).
        if (localLeadingX > 0)
        {
            g.setColour(juce::Colour{0xff0e1013}.withAlpha(0.35f * dimProgress));
            g.fillRect(0, 0, localLeadingX, getHeight());
        }

        // Pre-baked 3-layer cast shadow strip along drawer leading edge (zero paint allocations).
        if (leftShadowStrip.isValid() && localLeadingX < getWidth())
        {
            const int shadowY = SettingsDrawer::panelTop - backdropTop;
            g.setOpacity(dimProgress);
            g.drawImageAt(leftShadowStrip, localLeadingX - shadowMarginLeft, shadowY);
            g.setOpacity(1.0f);
        }
    }

  private:
    void buildLeftShadowStrip()
    {
        constexpr int w = shadowMarginLeft;
        constexpr int h = SettingsDrawer::drawerHeight;
        leftShadowStrip = juce::Image(juce::Image::ARGB, w, h, true, juce::SoftwareImageType{});
        juce::Image::BitmapData bmp(leftShadowStrip, juce::Image::BitmapData::writeOnly);
        for (int y = 0; y < h; ++y)
        {
            // Subtle vertical feather in the very first/last 4 px matching top/bottom bezel contact.
            float edgeY = 1.0f;
            if (y < 4)
                edgeY = static_cast<float>(y + 1) / 5.0f;
            else if (y > h - 5)
                edgeY = static_cast<float>(h - y) / 5.0f;

            for (int x = 0; x < w; ++x)
            {
                const float dist = static_cast<float>((w - 1) - x);
                const float contact = 0.34f * std::exp(-(dist * dist) / (2.0f * 1.8f * 1.8f));
                const float key = 0.24f * std::exp(-(dist * dist) / (2.0f * 5.8f * 5.8f));
                const float ambient = 0.14f * std::exp(-(dist * dist) / (2.0f * 11.0f * 11.0f));
                const float alpha = std::clamp((contact + key + ambient) * edgeY, 0.0f, 0.72f);
                const auto aByte = static_cast<std::uint8_t>(std::lround(alpha * 255.0f));
                auto *px = reinterpret_cast<juce::PixelARGB *>(bmp.getPixelPointer(x, y));
                px->setARGB(aByte, static_cast<std::uint8_t>((18U * aByte) / 255U),
                            static_cast<std::uint8_t>((21U * aByte) / 255U),
                            static_cast<std::uint8_t>((25U * aByte) / 255U));
            }
        }
    }

    juce::Image leftShadowStrip;
    float dimProgress{};
    int leadingPanelX{SettingsDrawer::panelLeft + SettingsDrawer::drawerWidth};
};

class DrawerViewport final : public juce::Component
{
  public:
    explicit DrawerViewport(SettingsDrawer &content)
    {
        setInterceptsMouseClicks(false, true);
        setBounds(SettingsDrawer::panelLeft, SettingsDrawer::panelTop, SettingsDrawer::drawerWidth,
                  SettingsDrawer::drawerHeight);
        addChildComponent(content);
    }
};
} // namespace spaceit::ui::panel_detail
