// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (c) 2026 Roman Zaliubovskyi

#pragma once

#include "ControlLabel.h"
#include "DrawerDrawing.h"

namespace spaceit::ui
{
class SettingsDrawer::BrushedToggleWithLens final : public juce::Button
{
  public:
    BrushedToggleWithLens(const skin::AssetCache &assets, std::function<void()> onEscapeCb)
        : juce::Button("Reduce motion"), cache(assets), escapeCb(std::move(onEscapeCb))
    {
        setComponentID("reducedMotion");
        setName("Reduce motion");
        setTitle("Reduce motion");
        setDescription("Show a single spectrum and skip mechanical animations.");
        setClickingTogglesState(true);
        setWantsKeyboardFocus(true);
        setMouseCursor(juce::MouseCursor::PointingHandCursor);
    }

    void paintButton(juce::Graphics &g, bool isOver, bool) override
    {
        const auto toggleCentre = toggleMountLocal();
        const auto lens = lensCentreLocal();
        const bool disabled = !isEnabled();

        // Miniature chrome toggle (0.44x hardware proportion matching Gate 1 set-drawer mockup).
        // Shadow is rendered cleanly on parent SettingsDrawer surface to prevent vertical clipping.
        {
            juce::Graphics::ScopedSaveState saved(g);
            g.addTransform(juce::AffineTransform::scale(0.46f).translated(toggleCentre.x, toggleCentre.y));
            skin::drawToggle(g, {0.0f, 0.0f}, cache, leverVisualPos, hasKeyboardFocus(false),
                             isOver && !disabled, false);
        }
        skin::drawLens(g, lens, {.diameter = 10.5f, .glowLevel = disabled ? lensGlow * 0.55f : lensGlow});
    }

    [[nodiscard]] float leverPosition() const noexcept { return leverVisualPos; }
    [[nodiscard]] juce::Point<float> toggleMountInParent() const noexcept
    {
        return getPosition().toFloat() + toggleMountLocal();
    }

    void advance(double elapsed, bool reduced)
    {
        const float target = getToggleState() ? 1.0f : 0.0f;
        bool changed = false;
        if (reduced)
        {
            if (leverVisualPos != target || lensGlow != target)
            {
                leverVisualPos = lensGlow = target;
                changed = true;
            }
        }
        else
        {
            if (leverVisualPos != target)
            {
                const float step = static_cast<float>(elapsed / 0.09);
                leverVisualPos += juce::jlimit(-step, step, target - leverVisualPos);
                changed = true;
            }
            if (lensGlow != target)
            {
                const float step = static_cast<float>(elapsed / 0.12);
                lensGlow += juce::jlimit(-step, step, target - lensGlow);
                changed = true;
            }
        }
        if (changed)
            repaint();
    }

    void syncInstant(bool enabled)
    {
        setToggleState(enabled, juce::dontSendNotification);
        leverVisualPos = lensGlow = enabled ? 1.0f : 0.0f;
        repaint();
    }

    bool keyPressed(const juce::KeyPress &key) override
    {
        if (key.isKeyCode(juce::KeyPress::escapeKey) && escapeCb)
        {
            escapeCb();
            return true;
        }
        return juce::Button::keyPressed(key);
    }

  private:
    [[nodiscard]] juce::Point<float> toggleMountLocal() const noexcept
    {
        return {static_cast<float>(getWidth()) * 0.36f, static_cast<float>(getHeight()) * 0.50f};
    }

    [[nodiscard]] juce::Point<float> lensCentreLocal() const noexcept
    {
        return {static_cast<float>(getWidth()) * 0.78f, static_cast<float>(getHeight()) * 0.50f};
    }

    const skin::AssetCache &cache;
    std::function<void()> escapeCb;
    float leverVisualPos{};
    float lensGlow{};
};

// -----------------------------------------------------------------------------
// Custom Engraved Brushed-Metal Button (TYPEFACE LICENCE / BACK TO SETTINGS)
// -----------------------------------------------------------------------------
class SettingsDrawer::BrushedButton final : public juce::Button
{
  public:
    BrushedButton(const skin::EngravingRenderer &renderer, const juce::Image &plateRef, ControlLabel label,
                  std::function<void()> onEscapeCb)
        : juce::Button(label.title), engraving(renderer), plate(plateRef),
          upperCaption(juce::String{label.title}.toUpperCase().toStdString()), escapeCb(std::move(onEscapeCb))
    {
        setComponentID(label.id);
        setName(label.title);
        setTitle(label.title);
        setWantsKeyboardFocus(true);
        setMouseCursor(juce::MouseCursor::PointingHandCursor);
    }

    void setCaption(const juce::String &label, const juce::String &accessibleTitle = {})
    {
        setButtonText(label);
        const auto resolved = accessibleTitle.isNotEmpty() ? accessibleTitle : label;
        setName(resolved);
        setTitle(resolved);
        upperCaption = label.toUpperCase().toStdString();
        repaint();
    }

    void resized() override
    {
        const auto bounds = getLocalBounds().toFloat().reduced(2.0f);
        wellClip.clear();
        wellClip.addRoundedRectangle(bounds, 4.0f);
        wellNormalFill = juce::FillType(juce::ColourGradient{
            juce::Colour{0xff1c1e21}.withAlpha(0.14f), bounds.getX(), bounds.getY(),
            juce::Colours::white.withAlpha(0.10f), bounds.getX(), bounds.getBottom(), false});
        wellPressedFill = juce::FillType(juce::ColourGradient{
            juce::Colour{0xff181a1d}.withAlpha(0.28f), bounds.getX(), bounds.getY(),
            juce::Colours::white.withAlpha(0.06f), bounds.getX(), bounds.getBottom(), false});
    }

    void paintButton(juce::Graphics &g, bool isOver, bool isDown) override
    {
        const auto bounds = getLocalBounds().toFloat().reduced(2.0f);
        drawer_detail::drawBrushedWellFrame(g, plate, getPosition(), wellClip,
                                            isDown ? wellPressedFill : wellNormalFill, bounds, 4.0f,
                                            isOver && isEnabled(), hasKeyboardFocus(false));
        const float opacity = isEnabled() ? 1.0f : 0.55f;
        engraving.drawText(g, upperCaption, bounds.getCentre().translated(0.0f, isDown ? 0.6f : 0.0f),
                           {.size = 11.0f, .tracking = 0.22f, .opacity = opacity});
    }

    bool keyPressed(const juce::KeyPress &key) override
    {
        if (key.isKeyCode(juce::KeyPress::escapeKey) && escapeCb)
        {
            escapeCb();
            return true;
        }
        return juce::Button::keyPressed(key);
    }

  private:
    const skin::EngravingRenderer &engraving;
    const juce::Image &plate;
    std::string upperCaption;
    std::function<void()> escapeCb;
    juce::Path wellClip;
    juce::FillType wellNormalFill;
    juce::FillType wellPressedFill;
};
} // namespace spaceit::ui
