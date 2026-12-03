// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (c) 2026 Roman Zaliubovskyi

#pragma once

#include "ControlLabel.h"
#include "DrawerDrawing.h"

namespace spaceit::ui
{
class SettingsDrawer::BrushedSteppedSelector final : public juce::Component
{
  public:
    BrushedSteppedSelector(const skin::EngravingRenderer &renderer, const juce::Image &plateRef,
                           ControlLabel label, juce::String accessibleHelp, std::vector<juce::String> labels,
                           std::function<void()> onEscapeCb)
        : engraving(renderer), plate(plateRef), titleText(label.title), helpText(std::move(accessibleHelp)),
          options(std::move(labels)), escapeCb(std::move(onEscapeCb))
    {
        setComponentID(label.id);
        setName(titleText);
        setTitle(titleText);
        setDescription(helpText);
        setWantsKeyboardFocus(true);
        setAccessible(true);
        setMouseCursor(juce::MouseCursor::PointingHandCursor);
    }

    void setSelectedIndex(int idx, bool notify)
    {
        if (options.empty())
            return;
        const int clamped = std::clamp(idx, 0, static_cast<int>(options.size()) - 1);
        const bool changed = clamped != currentIndex || !customText.isEmpty();
        currentIndex = clamped;
        customText.clear();
        activeDisplayUpper = options[static_cast<std::size_t>(currentIndex)].toStdString();
        if (changed)
            repaint();
        if (notify && onChanged)
            onChanged(currentIndex);
    }

    void setCustomDisplayLabel(juce::String label, int nearestIndex)
    {
        currentIndex = std::clamp(nearestIndex, 0, std::max(0, static_cast<int>(options.size()) - 1));
        customText = std::move(label);
        activeDisplayUpper = customText.toStdString();
        repaint();
    }

    [[nodiscard]] int selectedIndex() const noexcept { return currentIndex; }
    [[nodiscard]] const juce::String &currentDisplayText() const
    {
        if (customText.isNotEmpty())
            return customText;
        if (currentIndex >= 0 && currentIndex < static_cast<int>(options.size()))
            return options[static_cast<std::size_t>(currentIndex)];
        return emptyFallback;
    }

    std::function<void(int)> onChanged;

    void resized() override
    {
        const auto bounds = getLocalBounds().toFloat().reduced(2.0f);
        wellClip.clear();
        wellClip.addRoundedRectangle(bounds, 3.5f);
        wellShadeFill = juce::FillType(juce::ColourGradient{
            juce::Colour{0xff1c1e21}.withAlpha(0.24f), bounds.getX(), bounds.getY(),
            juce::Colours::white.withAlpha(0.02f), bounds.getX(), bounds.getBottom(), false});

        const float midY = bounds.getCentreY();
        auto buildChevron = [&](juce::Path &dest, float cx, float dir) {
            juce::Path strokeSrc;
            strokeSrc.startNewSubPath(cx + dir * 2.6f, midY - 3.2f);
            strokeSrc.lineTo(cx - dir * 1.4f, midY);
            strokeSrc.lineTo(cx + dir * 2.6f, midY + 3.2f);
            dest.clear();
            juce::PathStrokeType{1.15f}.createStrokedPath(dest, strokeSrc);
        };
        buildChevron(leftChevronFill, bounds.getX() + 12.0f, 1.0f);
        buildChevron(rightChevronFill, bounds.getRight() - 12.0f, -1.0f);
    }

    void paint(juce::Graphics &g) override
    {
        const auto bounds = getLocalBounds().toFloat().reduced(2.0f);
        drawer_detail::drawBrushedWellFrame(g, plate, getPosition(), wellClip, wellShadeFill, bounds, 3.5f,
                                            hovered, hasKeyboardFocus(false));

        const float opacity = isEnabled() ? 1.0f : 0.55f;

        // Etched '<' and '>' chevrons matching brushed gate-1 drawer styling.
        for (const auto *chevFill : {&leftChevronFill, &rightChevronFill})
        {
            g.setColour(juce::Colour{0xfff2f4f5}.withAlpha(0.55f * opacity));
            g.fillPath(*chevFill, juce::AffineTransform::translation(0.5f, 0.5f));
            g.setColour(juce::Colour{0xff2c2f33}.withAlpha(0.88f * opacity));
            g.fillPath(*chevFill);
        }

        engraving.drawText(g, activeDisplayUpper, bounds.getCentre(),
                           {.size = 11.5f, .tracking = 0.20f, .opacity = opacity});
    }

    void mouseEnter(const juce::MouseEvent &) override
    {
        hovered = true;
        repaint();
    }
    void mouseExit(const juce::MouseEvent &) override
    {
        hovered = false;
        pressed = false;
        repaint();
    }

    void mouseDown(const juce::MouseEvent &e) override
    {
        if (!isEnabled() || !e.mods.isLeftButtonDown() || options.empty())
            return;
        grabKeyboardFocus();
        pressed = true;
        repaint();
    }

    void mouseUp(const juce::MouseEvent &e) override
    {
        const bool wasPressed = pressed;
        pressed = false;
        repaint();
        if (!wasPressed || !isEnabled() || !getLocalBounds().toFloat().contains(e.position))
            return;
        const int delta = e.position.x < static_cast<float>(getWidth()) * 0.42f ? -1 : 1;
        stepBy(delta);
    }

    void mouseWheelMove(const juce::MouseEvent &, const juce::MouseWheelDetails &wheel) override
    {
        if (!isEnabled() || wheel.deltaY == 0.0f)
            return;
        stepBy(wheel.deltaY > 0.0f ? 1 : -1);
    }

    bool keyPressed(const juce::KeyPress &key) override
    {
        if (!isEnabled())
            return false;
        const int code = key.getKeyCode();
        if (code == juce::KeyPress::escapeKey && escapeCb)
        {
            escapeCb();
            return true;
        }
        if (code == juce::KeyPress::leftKey || code == juce::KeyPress::downKey)
        {
            stepBy(-1);
            return true;
        }
        if (code == juce::KeyPress::rightKey || code == juce::KeyPress::upKey ||
            code == juce::KeyPress::spaceKey || code == juce::KeyPress::returnKey)
        {
            stepBy(1);
            return true;
        }
        return false;
    }

    void focusGained(FocusChangeType) override { repaint(); }
    void focusLost(FocusChangeType) override { repaint(); }

    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override
    {
        class Handler final : public juce::AccessibilityHandler
        {
          public:
            explicit Handler(BrushedSteppedSelector &s)
                : juce::AccessibilityHandler(s, juce::AccessibilityRole::button), owner(s)
            {
            }
            juce::String getTitle() const override { return owner.titleText; }
            juce::String getHelp() const override { return owner.helpText; }
            juce::String getDescription() const override { return owner.currentDisplayText(); }

          private:
            BrushedSteppedSelector &owner;
        };
        return std::make_unique<Handler>(*this);
    }

  private:
    void stepBy(int delta)
    {
        const int n = static_cast<int>(options.size());
        if (n <= 0)
            return;
        const int next = (currentIndex + delta + n) % n;
        setSelectedIndex(next, true);
    }

    const skin::EngravingRenderer &engraving;
    const juce::Image &plate;
    juce::String titleText;
    juce::String helpText;
    std::vector<juce::String> options;
    juce::String customText;
    juce::String emptyFallback;
    std::string activeDisplayUpper;
    std::function<void()> escapeCb;
    juce::Path wellClip;
    juce::FillType wellShadeFill;
    juce::Path leftChevronFill;
    juce::Path rightChevronFill;
    int currentIndex{};
    bool hovered{};
    bool pressed{};
};
} // namespace spaceit::ui
