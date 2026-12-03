// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (c) 2026 Roman Zaliubovskyi

#include "SpaceItPanel.h"

namespace spaceit::ui
{
using namespace panel_detail;

void SpaceItEditor::Panel::paint(juce::Graphics &graphics)
{
    skin::drawCabinet(graphics, cache);
    // Header lockup tightens SPACEIT (+1.9% H -> 71.7) and Pinyon Script signature (-0.4% H -> 97.1) for
    // ~3.5-3.6% H gap.
    cache.engraving().drawText(graphics, "SPACEIT", {640.0f, 71.7f}, {.size = 32.0f, .tracking = 0.38f});
    cache.engraving().drawText(graphics, "by Roman Zaliubovskyi", {640.0f, 97.1f},
                               {.size = 20.0f,
                                .tracking = 0.02f,
                                .font = skin::EngravingFont::pinyonScript,
                                .style = skin::EngravingStyle::signature});

    // Horizontal hairline (~70% H = 503 px) and vertical dividers at x=22% (282) and 78% (998).
    skin::engraveRule(graphics, cache.engraving(), 0x525501ULL, {98.0f, 503.0f, 1084.0f, 1.0f});
    skin::engraveRule(graphics, cache.engraving(), 0x525502ULL, {282.0f, 522.0f, 1.0f, 126.0f});
    skin::engraveRule(graphics, cache.engraving(), 0x525503ULL, {998.0f, 522.0f, 1.0f, 126.0f});

    // Paint procedural 3-layer hardware shadows unclipped across component boundaries.
    for (const auto &knob : knobs)
        skin::drawKnobShadow(graphics, knob->getPosition().toFloat() + knob->dialCentre(), cache,
                             knob->diameterPixels());
    for (const auto *control : {&bypass, &stereo, &freeze, &delta, &listen, &settings})
        control->paintShadow(graphics);
}

juce::Image SpaceItEditor::Panel::captureLive(juce::Point<int> canvas)
{
    const auto hadAssets = cache.isActive();
    useAssets(true);
    updateSwitches();
    lowSlope.syncFromParameter();
    highSlope.syncFromParameter();
    key.syncFilterParameters();
    main.syncFilterParameters();
    knobs[0]->setDimmed(bypass.getToggleState());
    juce::Image image(juce::Image::ARGB, canvas.x, canvas.y, true, juce::SoftwareImageType{});
    juce::Graphics graphics(image);
    graphics.addTransform(juce::AffineTransform::scale(static_cast<float>(canvas.x) / width,
                                                       static_cast<float>(canvas.y) / height));
    paintEntireComponent(graphics, false);
    useAssets(hadAssets);
    return image;
}

void SpaceItEditor::Panel::advanceForTest(double seconds)
{
    lastUpdate += seconds;
    updateSwitches();
    lowSlope.syncFromParameter();
    highSlope.syncFromParameter();
    key.syncFilterParameters();
    main.syncFilterParameters();
    knobs[0]->setDimmed(bypass.getToggleState());
    constexpr double dt = 0.015;
    for (std::size_t tick = 0; static_cast<double>(tick) * dt < seconds; ++tick)
    {
        const double step = std::min(dt, seconds - static_cast<double>(tick) * dt);
        for (auto *control : {&bypass, &settings, &stereo, &freeze, &delta, &listen})
            control->advance(step, reduced);
        advanceDrawer(step);
        for (auto &knob : knobs)
            knob->advanceReadout(reduced, step);
        if (drawerOpen || drawerPosition > 0.0f)
            drawer.updateReadouts(reduced, step);
    }
    syncStreams(lastUpdate);
    updateTooltip(Clock::now());
}

juce::Image SpaceItEditor::Panel::capture(bool showDrawer, juce::Point<int> canvas)
{
    const auto hadAssets = cache.isActive();
    const auto oldOpen = drawerOpen;
    useAssets(true);
    showSettings(showDrawer);
    advanceDrawer(0.18);
    updateSwitches();
    lowSlope.syncFromParameter();
    highSlope.syncFromParameter();
    key.syncFilterParameters();
    main.syncFilterParameters();
    knobs[0]->setDimmed(bypass.getToggleState());
    for (auto *control : {&bypass, &settings, &stereo, &freeze, &delta, &listen})
        control->advance(0.25, true);
    drawer.setSettingsButtonPress(settings.currentPressProgress());
    drawer.updateReadouts(true, 0.0);
    key.seedPreview();
    main.seedPreview();
    juce::Image image(juce::Image::ARGB, canvas.x, canvas.y, true, juce::SoftwareImageType{});
    juce::Graphics graphics(image);
    graphics.addTransform(juce::AffineTransform::scale(static_cast<float>(canvas.x) / width,
                                                       static_cast<float>(canvas.y) / height));
    paintEntireComponent(graphics, false);
    key.clear();
    main.clear();
    showSettings(oldOpen);
    advanceDrawer(0.18);
    updateSwitches();
    knobs[0]->setDimmed(bypass.getToggleState());
    for (auto *control : {&bypass, &settings, &stereo, &freeze, &delta, &listen})
        control->advance(0.25, true);
    useAssets(hadAssets);
    return image;
}

} // namespace spaceit::ui
