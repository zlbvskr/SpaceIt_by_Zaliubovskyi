// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (c) 2026 Roman Zaliubovskyi

#include "SpaceKnob.h"
#include "EngravingRenderer.h"
#include "NumberFormatter.h"
#include "assets/FaceplateDrawing.h"

namespace spaceit::ui
{
SpaceKnob::SpaceKnob(const skin::AssetCache &cache, ControlLabel control, int size)
    : assets(cache), paramId(control.id), diameter(size), label(control.title)
{
    setComponentID(control.id);
    setName(control.title);
    setTitle(control.title);
    setDescription(
        "Drag up or down. Shift adjusts finely. Double-click resets. Arrow keys and wheel adjust the value.");
    setSliderStyle(juce::Slider::RotaryVerticalDrag);
    setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    setWantsKeyboardFocus(true);
    setMouseCursor(juce::MouseCursor::PointingHandCursor);
    syncAssets(assets.isActive());
}

void SpaceKnob::syncAssets(bool active)
{
    if (active && diameter == 70 && assets.image(skin::Asset::knobStandard).isValid())
    {
        if (!mip98.isValid())
            mip98 = skin::lanczosResize(assets.image(skin::Asset::knobStandard), 98);
    }
    else if (!active)
    {
        mip98 = {};
    }
}

void SpaceKnob::setCompactLabel(bool compact) noexcept
{
    if (compactLabel != compact)
    {
        compactLabel = compact;
        updateCachedLabel();
        repaint();
    }
}

void SpaceKnob::setGeometry(Geometry geometry)
{
    knobY = static_cast<float>(geometry.knobY);
    labelY = static_cast<float>(geometry.labelY);
    stepped = geometry.stepped;
    updateCachedLabel();
}

void SpaceKnob::updateCachedLabel()
{
    const float fontSize = diameter == 180 ? 22.0f : (compactLabel ? 11.0f : 13.5f);
    const float tracking = compactLabel ? 0.22f : 0.32f;
    const auto path = assets.engraving().letteringPath(label, fontSize, tracking);
    cachedLabelBounds = path.getBounds().withCentre({static_cast<float>(getWidth()) * 0.5f, labelY});
}

void SpaceKnob::resized()
{
    updateCachedLabel();
}

void SpaceKnob::paint(juce::Graphics &g)
{
    const auto position = static_cast<float>(valueToProportionOfLength(getValue()));
    const auto centre = juce::Point<float>{static_cast<float>(getWidth()) * 0.5f, knobY};
    const bool disabled = !isEnabled();
    const float physPx = g.getInternalContext().getPhysicalPixelScaleFactor() * static_cast<float>(diameter) *
                         (1000.0f / 932.0f);
    const juce::Image *mip = (mip98.isValid() && std::abs(physPx - 98.0f) <= 7.0f) ? &mip98 : nullptr;
    skin::drawKnob(g, centre, assets,
                   {.diameter = diameter,
                    .position = position,
                    .focused = hasKeyboardFocus(false),
                    .hovered = hovered && !disabled,
                    .dimmed = dimmed || disabled,
                    .drawShadow = drawsShadow,
                    .spriteOverride = mip});

    const float fontSize = diameter == 180 ? 22.0f : (compactLabel ? 11.0f : 13.5f);
    const float tracking = compactLabel ? 0.22f : 0.32f;
    const float labelOpacity = disabled ? 0.55f : 1.0f;
    const juce::Point<float> textAnchor{centre.x, labelY};
    if (readoutOpacity < 1.0f)
        assets.engraving().drawText(
            g, label, textAnchor,
            {.size = fontSize, .tracking = tracking, .opacity = (1.0f - readoutOpacity) * labelOpacity});

    if (readoutOpacity > 0.0f && !valueText.empty())
        assets.engraving().drawText(g, valueText, textAnchor,
                                    {.size = compactLabel ? 11.0f : fontSize,
                                     .tracking = 0.12f,
                                     .opacity = readoutOpacity * labelOpacity});
}

void SpaceKnob::valueChanged()
{
    if (isShowing())
        showReadout();
    repaint();
}

void SpaceKnob::mouseEnter(const juce::MouseEvent &)
{
    if (!hovered)
    {
        hovered = true;
        repaint();
    }
}

void SpaceKnob::mouseExit(const juce::MouseEvent &)
{
    if (hovered)
    {
        hovered = false;
        repaint();
    }
}

void SpaceKnob::mouseDown(const juce::MouseEvent &event)
{
    if (!isEnabled() || !event.mods.isLeftButtonDown())
        return;
    grabKeyboardFocus();
    dragPosition = static_cast<float>(valueToProportionOfLength(getValue()));
    lastY = event.position.y;
    drag.emplace(*this);
    showReadout();
}

void SpaceKnob::mouseDrag(const juce::MouseEvent &event)
{
    if (!drag)
        return;
    const auto speed = event.mods.isShiftDown() ? 0.0008f : 0.005f;
    dragPosition = juce::jlimit(0.0f, 1.0f, dragPosition + (lastY - event.position.y) * speed);
    lastY = event.position.y;
    moveTo(proportionOfLengthToValue(dragPosition));
}

void SpaceKnob::mouseUp(const juce::MouseEvent &)
{
    endDrag();
}

void SpaceKnob::mouseDoubleClick(const juce::MouseEvent &event)
{
    if (!event.mods.isPopupMenu())
    {
        moveTo(getDoubleClickReturnValue());
        dragPosition = static_cast<float>(valueToProportionOfLength(getValue()));
    }
}

void SpaceKnob::mouseWheelMove(const juce::MouseEvent &event, const juce::MouseWheelDetails &wheel)
{
    if (wheel.deltaY != 0.0f)
        adjust(wheel.deltaY > 0.0f ? 1.0 : -1.0, event.mods.isShiftDown());
}

bool SpaceKnob::keyPressed(const juce::KeyPress &key)
{
    const auto code = key.getKeyCode();
    const auto fine = key.getModifiers().isShiftDown();
    if (code == juce::KeyPress::upKey || code == juce::KeyPress::rightKey)
        adjust(1, fine);
    else if (code == juce::KeyPress::downKey || code == juce::KeyPress::leftKey)
        adjust(-1, fine);
    else if (code == juce::KeyPress::pageUpKey)
        adjust(10, fine);
    else if (code == juce::KeyPress::pageDownKey)
        adjust(-10, fine);
    else if (code == juce::KeyPress::homeKey)
        moveTo(getMinimum());
    else if (code == juce::KeyPress::endKey)
        moveTo(getMaximum());
    else
        return false;
    return true;
}

void SpaceKnob::adjust(double steps, bool fine)
{
    const auto position = valueToProportionOfLength(getValue()) + steps * (stepped ? 1.0 : fine ? 0.001 : 0.01);
    moveTo(proportionOfLengthToValue(juce::jlimit(0.0, 1.0, position)));
}

void SpaceKnob::moveTo(double value)
{
    if (!isEnabled())
        return;
    const auto target = limit ? limit(value) : value;
    if (target != getValue())
    {
        if (drag)
            setValue(target, juce::sendNotificationSync);
        else
        {
            const ScopedDragNotification gesture(*this);
            setValue(target, juce::sendNotificationSync);
        }
    }
    showReadout();
}

void SpaceKnob::showReadout()
{
    lastWallMs = juce::Time::getMillisecondCounterHiRes();
    if (!showingValue)
        readoutStarted = readoutClockMs;
    readoutTouched = readoutClockMs;
    showingValue = true;

    const auto text = NumberFormatter::formatParameter(paramId, getValue());
    if (text != valueText)
    {
        valueText = text;
        repaint();
    }
}

void SpaceKnob::advanceReadout(bool reducedMotion, double dtSeconds)
{
    if (!showingValue)
        return;

    const double wallNow = juce::Time::getMillisecondCounterHiRes();
    const double deltaMs = dtSeconds > 0.0 ? dtSeconds * 1000.0 : std::clamp(wallNow - lastWallMs, 0.0, 100.0);
    lastWallMs = wallNow;
    readoutClockMs += deltaMs;

    const auto age = drag ? 0.0 : readoutClockMs - readoutTouched;
    const auto fadeIn = juce::jlimit(0.0, 1.0, (readoutClockMs - readoutStarted) / 100.0);
    const auto fadeOut = juce::jlimit(0.0, 1.0, (800.0 - age) / 150.0);
    const auto opacity =
        reducedMotion ? (age < 800.0 ? 1.0f : 0.0f) : static_cast<float>(std::min(fadeIn, fadeOut));
    if (readoutOpacity != opacity)
    {
        readoutOpacity = opacity;
        repaint();
    }
    if (age >= 800.0)
        showingValue = false;
}

void SpaceKnob::hideReadout()
{
    showingValue = false;
    if (readoutOpacity > 0.0f)
    {
        readoutOpacity = 0.0f;
        repaint();
    }
}

void SpaceKnob::setDimmed(bool shouldDim) noexcept
{
    if (dimmed != shouldDim)
    {
        dimmed = shouldDim;
        repaint();
    }
}

void SpaceKnob::focusGained(FocusChangeType)
{
    repaint();
}
void SpaceKnob::focusLost(FocusChangeType)
{
    endDrag();
    repaint();
}

void SpaceKnob::endDrag() noexcept
{
    if (drag)
        readoutTouched = readoutClockMs;
    drag.reset();
}
} // namespace spaceit::ui
