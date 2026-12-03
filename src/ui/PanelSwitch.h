// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (c) 2026 Roman Zaliubovskyi

#pragma once

#include "ControlLabel.h"
#include "EngravingRenderer.h"
#include "SettingsDrawer.h"
#include "assets/FaceplateDrawing.h"
#include <algorithm>
#include <array>
#include <cmath>

namespace spaceit::ui::panel_detail
{
// 90 ms ease with <= 3% overshoot for mechanical toggle levers.
inline float toggleOvershootCurve(float t) noexcept
{
    const float x = juce::jlimit(0.0f, 1.0f, t);
    if (x <= 0.0f)
        return 0.0f;
    if (x >= 1.0f)
        return 1.0f;
    const float smooth = x * x * (3.0f - 2.0f * x);
    const float wave = std::sin(x * juce::MathConstants<float>::pi * 1.45f);
    return smooth + 0.022f * wave * (1.0f - x) * x * 4.0f;
}

class Switch final : public juce::Button
{
  public:
    Switch(const skin::AssetCache &assets, ControlLabel label, bool isPush = false, bool hasLamp = false)
        : juce::Button(label.title), cache(assets), push(isPush), lamp(hasLamp), cachedLabel(label.title)
    {
        setComponentID(label.id);
        setTitle(label.title);
        setClickingTogglesState(true);
        setWantsKeyboardFocus(true);
        setMouseCursor(juce::MouseCursor::PointingHandCursor);
    }

    void setTooltipText(juce::String text) { tooltipString = std::move(text); }
    [[nodiscard]] const juce::String &tooltipText() const noexcept { return tooltipString; }

    void resized() override { updateDiamond(); }

    [[nodiscard]] juce::Point<float> mount() const noexcept
    {
        // Component bounds are {centreX - halfW, 510, w, 160} -> panel y=579 is local y=69.
        return {static_cast<float>(getWidth()) * 0.5f, 69.0f};
    }

    [[nodiscard]] juce::Point<float> lensCentre() const noexcept
    {
        // panel y=518 is local y=8 -> 511..525, cleanly above UP lever tip (530.6).
        return {static_cast<float>(getWidth()) * 0.5f, 8.0f};
    }

    [[nodiscard]] juce::Point<float> labelCentre() const noexcept
    {
        // panel y=639 is local y=129 -> [634..644], >= 15.5 px clear of corner screws and toggle bottom.
        return {static_cast<float>(getWidth()) * 0.5f, 129.0f};
    }

    [[nodiscard]] std::array<juce::Rectangle<float>, 3> visibleParts() const
    {
        const auto centre = mount();
        auto hardware = push ? juce::Rectangle<float>{67.0f, 67.0f}.withCentre(centre)
                             : juce::Rectangle<float>{48.0f, 84.0f}.withCentre({centre.x, centre.y - 4.0f});
        if (getComponentID() == "stereoMode")
            hardware = hardware.getUnion(juce::Rectangle<float>{82.0f, 18.0f}.withCentre({centre.x, 38.0f}));
        const auto labelPath = cache.engraving().letteringPath(getName(), 13.0f, 0.30f);
        auto lbl = labelPath.getBounds().withCentre(labelCentre());
        const auto lensBox =
            lamp ? juce::Rectangle<float>{14.0f, 14.0f}.withCentre(lensCentre()) : juce::Rectangle<float>{};
        const auto offsetX = static_cast<float>(getX());
        const auto offsetY = static_cast<float>(getY());
        return {hardware.translated(offsetX, offsetY), lbl.translated(offsetX, offsetY),
                lensBox.isEmpty() ? lensBox : lensBox.translated(offsetX, offsetY)};
    }

    void paintShadow(juce::Graphics &graphics) const
    {
        const auto panelCentre = mount().translated(static_cast<float>(getX()), static_cast<float>(getY()));
        if (push)
            skin::drawPushShadow(graphics, panelCentre, cache,
                                 {.diameter = 67.0f, .pressProgress = pressProgress});
        else
            skin::drawToggleShadow(graphics, panelCentre, cache, leverVisualPos);
    }

    void paintButton(juce::Graphics &graphics, bool isOver, bool isDown) override
    {
        const auto focus = hasKeyboardFocus(false);
        const auto centre = mount();
        const bool disabled = !isEnabled();
        const bool hovered = isOver && !disabled;
        const float activeOpacity = disabled ? 0.58f : 1.0f;

        if (push)
            skin::drawPush(graphics, centre, cache, {.diameter = 67.0f, .pressProgress = pressProgress}, focus,
                           hovered, false);
        else
            skin::drawToggle(graphics, centre, cache, leverVisualPos, focus, hovered, false);

        if (disabled)
        {
            graphics.setColour(juce::Colour{0xff1f2124}.withAlpha(0.18f));
            graphics.fillEllipse(
                juce::Rectangle<float>{push ? 64.0f : 44.0f, push ? 64.0f : 44.0f}.withCentre(centre));
        }

        if (lamp)
            skin::drawLens(graphics, lensCentre(),
                           {.diameter = 14.0f, .glowLevel = disabled ? lensGlow * 0.55f : lensGlow});

        cache.engraving().drawText(graphics, cachedLabel, labelCentre(),
                                   {.size = 13.0f, .tracking = 0.30f, .opacity = activeOpacity});

        if (getComponentID() == "stereoMode")
        {
            const bool isMs = getToggleState();
            cache.engraving().drawText(
                graphics, "L/R", {centre.x - 31.0f, 38.0f},
                {.size = 10.5f,
                 .tracking = 0.16f,
                 .opacity = activeOpacity,
                 .style = isMs ? skin::EngravingStyle::standard : skin::EngravingStyle::enamelChampagne});
            cache.engraving().drawText(
                graphics, "M/S", {centre.x + 31.0f, 38.0f},
                {.size = 10.5f,
                 .tracking = 0.16f,
                 .opacity = activeOpacity,
                 .style = isMs ? skin::EngravingStyle::enamelChampagne : skin::EngravingStyle::standard});
        }
        if (armed)
            cache.engraving().drawText(graphics, "ARMED", {centre.x, 106.0f},
                                       {.size = 8.5f, .tracking = 0.18f, .opacity = activeOpacity});
        if (modified)
            cache.engraving().drawCachedPath(graphics, 0x444941ULL, diamond, {}, activeOpacity);
    }

    void advance(double elapsed, bool reduced)
    {
        constexpr double pressSeconds = 0.09;
        constexpr double lensSeconds = 0.12;
        const bool moved = push ? advanceFade(pressProgress, getToggleState() || isDown() ? 1.0f : 0.0f,
                                              static_cast<float>(elapsed / pressSeconds), reduced)
                                : advanceLever(elapsed, reduced);
        const bool lit =
            lamp && advanceFade(lensGlow, lampTarget(), static_cast<float>(elapsed / lensSeconds), reduced);
        if (!moved && !lit)
            return;
        repaint();
        if (auto *parent = getParentComponent())
            parent->repaint(getBounds().expanded(36));
    }

    void setArmed(bool value)
    {
        if (armed != value)
        {
            armed = value;
            repaint();
        }
    }

    void setModified(bool value)
    {
        if (modified != value)
        {
            modified = value;
            setDescription(modified ? "Open or close Settings. Advanced settings differ from their defaults."
                                    : "Open or close the in-window settings drawer.");
            repaint();
        }
    }

    [[nodiscard]] float currentPressProgress() const noexcept { return pressProgress; }

  private:
    static bool advanceFade(float &value, float target, float step, bool reduced)
    {
        if (value == target)
            return false;
        if (reduced)
            value = target;
        else
            value += juce::jlimit(-step, step, target - value);
        return true;
    }

    bool advanceLever(double elapsed, bool reduced)
    {
        const auto target = getToggleState() ? 1.0f : 0.0f;
        if (reduced)
        {
            if (leverPhase == target && leverVisualPos == target)
                return false;
            leverStart = leverPhase = leverVisualPos = target;
            leverTimer = 1.0f;
            return true;
        }

        if (leverTarget != target)
        {
            leverStart = leverVisualPos;
            leverTarget = target;
            leverTimer = 0.0f;
        }
        if (!(leverTimer < 1.0f))
            return false;
        constexpr double travelSeconds = 0.09;
        leverTimer = std::min(1.0f, leverTimer + static_cast<float>(elapsed / travelSeconds));
        const float curve = toggleOvershootCurve(leverTimer);
        leverVisualPos = leverStart + (leverTarget - leverStart) * curve;
        leverPhase = leverVisualPos;
        return true;
    }

    [[nodiscard]] float lampTarget() const noexcept
    {
        if (getComponentID() == "freeze")
            return getToggleState() ? (armed ? 0.45f : 1.0f) : 0.0f;
        return getToggleState() ? 1.0f : 0.0f;
    }

    void updateDiamond()
    {
        if (getComponentID() != "settings")
            return;
        const auto lbl = cache.engraving().letteringPath(getName(), 13.0f, 0.30f);
        const auto placed = lbl.getBounds().withCentre(labelCentre());
        const auto x = placed.getRight() + 10.0f;
        const auto y = labelCentre().y;
        diamond.clear();
        diamond.startNewSubPath(x, y - 4.0f);
        diamond.lineTo(x + 4.0f, y);
        diamond.lineTo(x, y + 4.0f);
        diamond.lineTo(x - 4.0f, y);
        diamond.closeSubPath();
    }

    const skin::AssetCache &cache;
    const bool push;
    const bool lamp;
    std::string cachedLabel;
    juce::Path diamond;
    juce::String tooltipString;
    float leverStart{}, leverTarget{}, leverPhase{}, leverVisualPos{}, leverTimer{1.0f};
    float pressProgress{};
    float lensGlow{};
    bool armed{}, modified{};
};
} // namespace spaceit::ui::panel_detail
