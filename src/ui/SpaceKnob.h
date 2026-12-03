// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (c) 2026 Roman Zaliubovskyi

#pragma once

#include "ControlLabel.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <optional>
#include <string>

namespace spaceit::ui::skin
{
class AssetCache;
}

namespace spaceit::ui
{
class SpaceKnob final : public juce::Slider
{
  public:
    SpaceKnob(const skin::AssetCache &, ControlLabel, int diameter);
    void paint(juce::Graphics &) override;
    void resized() override;
    void valueChanged() override;
    void mouseEnter(const juce::MouseEvent &) override;
    void mouseExit(const juce::MouseEvent &) override;
    void mouseDown(const juce::MouseEvent &) override;
    void mouseDrag(const juce::MouseEvent &) override;
    void mouseUp(const juce::MouseEvent &) override;
    void mouseDoubleClick(const juce::MouseEvent &) override;
    void mouseWheelMove(const juce::MouseEvent &, const juce::MouseWheelDetails &) override;
    bool keyPressed(const juce::KeyPress &) override;
    void focusGained(FocusChangeType) override;
    void focusLost(FocusChangeType) override;
    void endDrag() noexcept;
    void advanceReadout(bool reducedMotion, double dtSeconds = 0.0);
    void hideReadout();
    void setDimmed(bool shouldDim) noexcept;
    void setDrawsShadow(bool shouldDraw) noexcept { drawsShadow = shouldDraw; }
    void setCompactLabel(bool compact) noexcept;
    void syncAssets(bool active);
    void setTooltipText(juce::String text) { tooltipString = std::move(text); }
    [[nodiscard]] const juce::String &tooltipText() const noexcept { return tooltipString; }
    [[nodiscard]] float valueReadoutOpacity() const noexcept { return readoutOpacity; }
    [[nodiscard]] bool isDragging() const noexcept { return drag.has_value(); }
    [[nodiscard]] bool isHovered() const noexcept { return hovered; }
    [[nodiscard]] int diameterPixels() const noexcept { return diameter; }
    [[nodiscard]] juce::Point<float> dialCentre() const noexcept
    {
        return {static_cast<float>(getWidth()) * 0.5f, knobY};
    }
    [[nodiscard]] juce::Point<float> labelCentre() const noexcept { return cachedLabelBounds.getCentre(); }
    [[nodiscard]] juce::Rectangle<float> labelBounds() const noexcept { return cachedLabelBounds; }
    struct Geometry
    {
        int knobY;
        int labelY;
        bool stepped{};
    };

    void setGeometry(Geometry);

    std::function<double(double)> limit;

  private:
    void adjust(double steps, bool fine);
    void moveTo(double value);
    void showReadout();
    void updateCachedLabel();

    const skin::AssetCache &assets;
    const std::string paramId;
    const int diameter;
    const std::string label;
    std::string valueText;
    juce::String tooltipString;
    juce::Image mip98;
    juce::Rectangle<float> cachedLabelBounds;
    double readoutStarted{}, readoutTouched{}, readoutClockMs{}, lastWallMs{};
    float readoutOpacity{};
    bool showingValue{}, hovered{}, dimmed{};
    float knobY{}, labelY{};
    float lastY{}, dragPosition{};
    bool stepped{}, drawsShadow{true}, compactLabel{};
    std::optional<ScopedDragNotification> drag;
};
} // namespace spaceit::ui
