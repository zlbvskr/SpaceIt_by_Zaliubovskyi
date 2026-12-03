// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (c) 2026 Roman Zaliubovskyi

#include "DrawerSelector.h"
#include "DrawerButtons.h"
#include "DrawerGuide.h"

namespace spaceit::ui
{
using namespace drawer_detail;

void SettingsDrawer::resized()
{
    scaleSelector->setBounds(288, 232, 150, 26);
    rendererSelector->setBounds(288, 266, 150, 26);
    reducedToggle->setBounds(354, 297, 90, 34);
    guideView->setBounds(24, 370, 414, 134);
    licenceView->setBounds(24, 52, 414, 504);
    licenceButton->setBounds(74, 594, 188, 28);
}

void SettingsDrawer::paint(juce::Graphics &g)
{
    paintMetalPlate(g);

    if (licenceView->isVisible())
    {
        cache.engraving().drawText(
            g, "ABOUT & LICENCES", {24.0f, 24.0f},
            {.size = 17.5f, .tracking = 0.26f, .justification = juce::Justification::centredLeft});
        skin::engraveRule(g, cache.engraving(), 0x445301ULL, {24.0f, 39.0f, 414.0f, 1.0f});
    }
    else
    {
        paintAdvancedSection(g);

        paintAppSection(g);

        paintGuideAndAbout(g);
    }

    // Engraved dismiss hint + live SET button shadow locked beneath stationary SET across slide animation.
    cache.engraving().drawText(g, "ESC OR SET TO CLOSE", {168.0f, 642.0f}, {.size = 9.5f, .tracking = 0.24f});
    skin::drawPushShadow(
        g, {1126.0f - static_cast<float>(panelLeft + getX()), 579.0f - static_cast<float>(panelTop + getY())},
        cache, {.diameter = 67.0f, .pressProgress = setPressProgress});
}

void SettingsDrawer::paintMetalPlate(juce::Graphics &g)
{
    const auto bounds = getLocalBounds().toFloat();
    const auto plate = bounds.reduced(1.0f);

    // Cold brushed aluminum drawer plate with neutral metallic bevel and restrained chamfered leading edge.
    {
        juce::Graphics::ScopedSaveState saved(g);
        g.reduceClipRegion(metalClip);
        paintBrushedPatch(g, bakedPlate, {0, 0}, plate);
        g.setFillType(metalLighting);
        g.fillRect(plate);
    }

    // Polished neutral metallic chamfer along leading left edge and perimeter (zero white glare halo).
    g.setColour(juce::Colour{0xff3d4147}.withAlpha(0.78f));
    g.drawRoundedRectangle(bounds.reduced(0.5f), 4.0f, 1.0f);
    g.setColour(juce::Colour{0xfff2f4f5}.withAlpha(0.28f));
    g.drawHorizontalLine(1, 5.0f, bounds.getWidth() - 5.0f);
    g.setFillType(chamferFill);
    g.fillRect(1.5f, 3.0f, 4.0f, bounds.getHeight() - 6.0f);
    g.setColour(juce::Colour{0xfff2f4f5}.withAlpha(0.42f));
    g.drawVerticalLine(1, 4.0f, bounds.getHeight() - 4.0f);
}

void SettingsDrawer::paintAdvancedSection(juce::Graphics &g)
{
    // 1. ADVANCED section
    cache.engraving().drawText(
        g, "ADVANCED", {24.0f, 24.0f},
        {.size = 17.5f, .tracking = 0.28f, .justification = juce::Justification::centredLeft});
    skin::engraveRule(g, cache.engraving(), 0x445302ULL, {24.0f, 39.0f, 414.0f, 1.0f});

    for (std::size_t i = 0; i < knobs.size(); ++i)
    {
        const auto &knob = knobs[i];
        const auto centre = knob->getPosition().toFloat() + knob->dialCentre();
        skin::drawKnobShadow(g, centre, cache, knob->diameterPixels());

        // Steady engraved tabular parameter readout beneath label when not cross-fading.
        const float activeFade = 1.0f - std::clamp(knob->valueReadoutOpacity(), 0.0f, 1.0f);
        if (activeFade > 0.02f && !cachedReadoutTexts[i].empty())
        {
            cache.engraving().drawText(g, cachedReadoutTexts[i],
                                       {centre.x, static_cast<float>(advancedSpecs[i].readoutY)},
                                       {.size = 11.0f, .tracking = 0.12f, .opacity = activeFade});
        }
    }
}

void SettingsDrawer::paintAppSection(juce::Graphics &g)
{
    // 2. APP section
    cache.engraving().drawText(
        g, "APP", {24.0f, 206.0f},
        {.size = 17.5f, .tracking = 0.28f, .justification = juce::Justification::centredLeft});
    skin::engraveRule(g, cache.engraving(), 0x445303ULL, {24.0f, 221.0f, 414.0f, 1.0f});
    cache.engraving().drawText(
        g, "UI SCALE", {24.0f, 245.0f},
        {.size = 12.5f, .tracking = 0.24f, .justification = juce::Justification::centredLeft});
    cache.engraving().drawText(
        g, "RENDERER", {24.0f, 279.0f},
        {.size = 12.5f, .tracking = 0.24f, .justification = juce::Justification::centredLeft});
    cache.engraving().drawText(
        g, "REDUCE MOTION", {24.0f, 313.0f},
        {.size = 12.5f, .tracking = 0.24f, .justification = juce::Justification::centredLeft});
    if (reducedToggle)
    {
        const juce::Graphics::ScopedSaveState toggleShadowState(g);
        const auto togglePos = reducedToggle->toggleMountInParent();
        g.addTransform(juce::AffineTransform::scale(0.46f).translated(togglePos.x, togglePos.y));
        skin::drawToggleShadow(g, {0.0f, 0.0f}, cache, reducedToggle->leverPosition());
    }
}

void SettingsDrawer::paintGuideAndAbout(juce::Graphics &g)
{
    // 3. GUIDE section
    cache.engraving().drawText(
        g, "GUIDE", {24.0f, 344.0f},
        {.size = 17.5f, .tracking = 0.28f, .justification = juce::Justification::centredLeft});
    skin::engraveRule(g, cache.engraving(), 0x445304ULL, {24.0f, 359.0f, 414.0f, 1.0f});

    // 4. ABOUT section (positioned cleanly left of SET push-button at panel {1126, 579} -> local {366,
    // 553})
    cache.engraving().drawText(
        g, "ABOUT", {24.0f, 520.0f},
        {.size = 17.5f, .tracking = 0.28f, .justification = juce::Justification::centredLeft});
    skin::engraveRule(g, cache.engraving(), 0x445305ULL, {24.0f, 535.0f, 278.0f, 1.0f});
    cache.engraving().drawText(g, "by Roman Zaliubovskyi", {168.0f, 556.0f},
                               {.size = 21.0f,
                                .tracking = 0.02f,
                                .font = skin::EngravingFont::pinyonScript,
                                .style = skin::EngravingStyle::signature});
    cache.engraving().drawText(g, "SPACEIT " SPACEIT_VERSION_STRING, {168.0f, 579.0f},
                               {.size = 11.0f, .tracking = 0.20f});
}

bool SettingsDrawer::keyPressed(const juce::KeyPress &key)
{
    if (key.isKeyCode(juce::KeyPress::escapeKey))
    {
        triggerClose();
        return true;
    }
    if (!key.isKeyCode(juce::KeyPress::tabKey))
        return false;

    const bool reverse = key.getModifiers().isShiftDown();
    const std::array<juce::Component *, 10> focusOrder{
        knobs[0].get(),         knobs[1].get(),      knobs[2].get(),  knobs[3].get(),      scaleSelector.get(),
        rendererSelector.get(), reducedToggle.get(), guideView.get(), licenceButton.get(), licenceView.get()};

    auto *focused = juce::Component::getCurrentlyFocusedComponent();
    auto start = std::find(focusOrder.begin(), focusOrder.end(), focused) - focusOrder.begin();
    const auto count = static_cast<std::ptrdiff_t>(focusOrder.size());
    if (start == count && !reverse)
        start = -1;

    for (std::ptrdiff_t offset = 1; offset <= count; ++offset)
    {
        auto *next =
            focusOrder[static_cast<std::size_t>((start + count + (reverse ? -offset : offset)) % count)];
        if (next != nullptr && next->isShowing() && next->isEnabled())
        {
            next->grabKeyboardFocus();
            break;
        }
    }
    return true;
}
} // namespace spaceit::ui
