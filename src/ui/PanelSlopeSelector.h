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
class SlopeSelector final : public juce::Component, private juce::AudioProcessorParameter::Listener
{
  public:
    SlopeSelector(const skin::AssetCache &assets, juce::AudioProcessorValueTreeState &state, ControlLabel label)
        : cache(assets), parameter(state.getParameter(label.id)), paramId(label.id)
    {
        setComponentID(label.id);
        setName(label.title);
        setTitle(label.title);
        setDescription("Detection key filter slope: 12, 24, or 48 dB/oct.");
        setTooltipText("Selects key detection filter slope (12, 24, or 48 dB/oct) for the key detector path.");
        setWantsKeyboardFocus(true);
        setMouseCursor(juce::MouseCursor::PointingHandCursor);
        if (parameter != nullptr)
        {
            selected = std::clamp(static_cast<int>(std::lround(parameter->getValue() * 2.0f)), 0, 2);
            parameter->addListener(this);
        }
    }

    ~SlopeSelector() override
    {
        if (parameter != nullptr)
            parameter->removeListener(this);
    }

    void setTooltipText(juce::String text) { tooltipString = std::move(text); }
    [[nodiscard]] const juce::String &tooltipText() const noexcept { return tooltipString; }
    [[nodiscard]] int selectedIndex() const noexcept { return selected; }

    void syncFromParameter()
    {
        if (parameter == nullptr)
            return;
        const int next = std::clamp(static_cast<int>(std::lround(parameter->getValue() * 2.0f)), 0, 2);
        if (next != selected)
        {
            selected = next;
            repaint();
        }
    }

    void paint(juce::Graphics &g) override
    {
        const auto bounds = getLocalBounds().toFloat().reduced(1.5f);
        const float segW = bounds.getWidth() / 3.0f;
        const bool disabled = !isEnabled();

        // Outer metallic slot outline preserving horizontal brushed grain beneath.
        g.setColour(juce::Colour{0xff4e5256}.withAlpha(0.68f));
        g.drawRoundedRectangle(bounds, 4.0f, 0.9f);

        constexpr std::array labels{"12", "24", "48"};
        for (int i = 0; i < 3; ++i)
        {
            const float leftPad = i == 0 ? 1.0f : 1.5f;
            const float rightPad = i == 2 ? 1.0f : 1.5f;
            const float segX = bounds.getX() + static_cast<float>(i) * segW + leftPad;
            const float segWidth = segW - leftPad - rightPad;
            const bool active = (i == selected);
            const bool hovered = (i == hoveredSegment && !active && !disabled);

            const auto box = juce::Rectangle<float>{segX, bounds.getY(), segWidth, bounds.getHeight()};
            if (active)
                paintPressedSegment(g, box, disabled);
            else
                paintRaisedSegment(g, box, disabled, hovered);
        }

        for (int div = 1; div <= 2; ++div)
        {
            const float x = bounds.getX() + static_cast<float>(div) * segW;
            skin::engraveRule(g, cache.engraving(), 0x534c00ULL + static_cast<std::uint64_t>(div),
                              {x - 0.5f, bounds.getY() + 2.5f, 1.0f, bounds.getHeight() - 5.0f});
        }

        for (int i = 0; i < 3; ++i)
        {
            const bool active = (i == selected);
            const float cx = bounds.getX() + (static_cast<float>(i) + 0.5f) * segW;
            const float cy = bounds.getCentreY() + (active ? 1.0f : 0.0f);
            cache.engraving().drawText(
                g, labels[static_cast<std::size_t>(i)], {cx, cy},
                {.size = 11.5f,
                 .tracking = 0.12f,
                 .opacity = disabled ? 0.55f : 1.0f,
                 .style = active ? skin::EngravingStyle::enamelPressed : skin::EngravingStyle::standard});
        }

        if (hasKeyboardFocus(false))
            skin::drawFocusRect(g, getLocalBounds().toFloat().reduced(0.5f), 4.5f);
    }

    void mouseMove(const juce::MouseEvent &event) override
    {
        const int next = segmentAt(event.position.x);
        if (next != hoveredSegment)
        {
            hoveredSegment = next;
            repaint();
        }
    }

    void mouseExit(const juce::MouseEvent &) override
    {
        if (hoveredSegment != -1)
        {
            hoveredSegment = -1;
            repaint();
        }
    }

    void mouseDown(const juce::MouseEvent &event) override
    {
        if (!isEnabled() || !event.mods.isLeftButtonDown())
            return;
        grabKeyboardFocus();
        selectIndex(segmentAt(event.position.x));
    }

    void mouseDoubleClick(const juce::MouseEvent &event) override
    {
        if (!isEnabled() || !event.mods.isLeftButtonDown())
            return;
        grabKeyboardFocus();
        const int defaultIdx =
            parameter != nullptr
                ? std::clamp(static_cast<int>(std::lround(parameter->getDefaultValue() * 2.0f)), 0, 2)
                : 1;
        selectIndex(defaultIdx);
    }

    bool keyPressed(const juce::KeyPress &key) override
    {
        const int code = key.getKeyCode();
        if (code == juce::KeyPress::leftKey || code == juce::KeyPress::downKey)
            selectIndex(std::max(0, selected - 1));
        else if (code == juce::KeyPress::rightKey || code == juce::KeyPress::upKey)
            selectIndex(std::min(2, selected + 1));
        else if (code == '1')
            selectIndex(0);
        else if (code == '2')
            selectIndex(1);
        else if (code == '3')
            selectIndex(2);
        else
            return false;
        return true;
    }

    void focusGained(FocusChangeType) override { repaint(); }
    void focusLost(FocusChangeType) override { repaint(); }

    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override
    {
        class Handler final : public juce::AccessibilityHandler
        {
          public:
            explicit Handler(SlopeSelector &owner)
                : AccessibilityHandler(owner, juce::AccessibilityRole::slider,
                                       juce::AccessibilityActions().addAction(
                                           juce::AccessibilityActionType::press,
                                           [&owner] { owner.selectIndex((owner.selected + 1) % 3); })),
                  owner(owner)
            {
            }
            juce::String getCurrentValueAsString() const
            {
                constexpr std::array names{"12 dB/oct", "24 dB/oct", "48 dB/oct"};
                return names[static_cast<std::size_t>(owner.selected)];
            }
            juce::String getDescription() const override { return getCurrentValueAsString(); }

          private:
            SlopeSelector &owner;
        };
        return std::make_unique<Handler>(*this);
    }

  private:
    static void paintPressedSegment(juce::Graphics &g, const juce::Rectangle<float> &box, bool disabled)
    {
        const auto pressedBox =
            juce::Rectangle<float>{box.getX(), box.getY() + 1.5f, box.getWidth(), box.getHeight() - 2.0f};
        g.setColour(juce::Colour{0xff222426}.withAlpha(disabled ? 0.42f : 0.64f));
        g.fillRoundedRectangle(pressedBox, 2.5f);
        g.setColour(juce::Colour{0xff08090b}.withAlpha(disabled ? 0.35f : 0.65f));
        g.drawHorizontalLine(static_cast<int>(std::floor(pressedBox.getY())), pressedBox.getX() + 1.5f,
                             pressedBox.getRight() - 1.5f);
        g.drawHorizontalLine(static_cast<int>(std::floor(pressedBox.getY())) + 1, pressedBox.getX() + 1.5f,
                             pressedBox.getRight() - 1.5f);
        g.fillRect(pressedBox.getX() + 0.5f, pressedBox.getY() + 1.0f, 1.2f, pressedBox.getHeight() - 2.5f);
        g.setColour(juce::Colour{0xff22252a}.withAlpha(0.72f));
        g.drawRoundedRectangle(pressedBox, 2.5f, 0.8f);
        g.setColour(juce::Colour{0xffe6e9ec}.withAlpha(disabled ? 0.16f : 0.30f));
        g.drawHorizontalLine(static_cast<int>(std::ceil(pressedBox.getBottom())) - 1, pressedBox.getX() + 2.0f,
                             pressedBox.getRight() - 2.0f);
    }

    static void paintRaisedSegment(juce::Graphics &g, const juce::Rectangle<float> &box, bool disabled,
                                   bool hovered)
    {
        const auto raisedBox =
            juce::Rectangle<float>{box.getX(), box.getY() + 0.5f, box.getWidth(), box.getHeight() - 1.5f};
        g.setColour(juce::Colour{0xfff4f6f8}.withAlpha(disabled ? 0.04f : (hovered ? 0.28f : 0.06f)));
        g.fillRoundedRectangle(raisedBox, 2.5f);
        g.setColour(juce::Colour{0xffffffff}.withAlpha(disabled ? 0.30f : 0.72f));
        g.drawHorizontalLine(static_cast<int>(std::floor(raisedBox.getY())), raisedBox.getX() + 2.0f,
                             raisedBox.getRight() - 2.0f);
        g.setColour(juce::Colour{0xff282b2e}.withAlpha(0.45f));
        g.drawRoundedRectangle(raisedBox, 2.5f, 0.75f);
        g.setColour(juce::Colour{0xff181b1f}.withAlpha(0.32f));
        g.drawHorizontalLine(static_cast<int>(std::ceil(raisedBox.getBottom())), raisedBox.getX() + 2.0f,
                             raisedBox.getRight() - 2.0f);
    }

    void parameterValueChanged(int, float newValue) override
    {
        const int next = std::clamp(static_cast<int>(std::lround(newValue * 2.0f)), 0, 2);
        if (next != selected)
        {
            selected = next;
            const juce::Component::SafePointer<SlopeSelector> self(this);
            juce::MessageManager::callAsync([self] {
                if (self != nullptr)
                    self->repaint();
            });
        }
    }

    void parameterGestureChanged(int, bool) override {}

    int segmentAt(float x) const noexcept
    {
        const float w = std::max(1.0f, static_cast<float>(getWidth()));
        return std::clamp(static_cast<int>(x / (w / 3.0f)), 0, 2);
    }

    void selectIndex(int index)
    {
        const int clamped = std::clamp(index, 0, 2);
        if (parameter == nullptr)
            return;
        selected = clamped;
        parameter->beginChangeGesture();
        parameter->setValueNotifyingHost(static_cast<float>(clamped) * 0.5f);
        parameter->endChangeGesture();
        repaint();
    }

    const skin::AssetCache &cache;
    juce::RangedAudioParameter *parameter{};
    std::string paramId;
    juce::String tooltipString;
    int selected{1};
    int hoveredSegment{-1};
};
} // namespace spaceit::ui::panel_detail
