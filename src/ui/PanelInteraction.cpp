// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (c) 2026 Roman Zaliubovskyi

#include "SpaceItPanel.h"

namespace spaceit::ui
{
using namespace panel_detail;

void SpaceItEditor::Panel::mouseMove(const juce::MouseEvent &event)
{
    const auto pos = event.getEventRelativeTo(this).getPosition();
    if (pos != lastPointerPos)
    {
        lastPointerPos = pos;
        hoverMovedAt = Clock::now();
        auto *target = event.originalComponent;
        if (target == this)
        {
            if (key.getBounds().contains(pos))
                target = &key;
            else if (main.getBounds().contains(pos))
                target = &main;
        }
        hoveredControl = target;
        tooltip.hide();
    }
}

void SpaceItEditor::Panel::mouseDown(const juce::MouseEvent &)
{
    hoverMovedAt = Clock::now();
    tooltip.hide();
}

void SpaceItEditor::Panel::mouseExit(const juce::MouseEvent &event)
{
    if (event.originalComponent == this || event.originalComponent == hoveredControl)
    {
        hoveredControl = nullptr;
        tooltip.hide();
    }
}

void SpaceItEditor::Panel::syncHostResizePercent(int widthPx)
{
    drawer.syncHostResizePercent(widthPx);
}

void SpaceItEditor::Panel::applyUiScale(int percent)
{
    if (auto *editor = getParentComponent())
    {
        const int targetW =
            std::clamp(juce::roundToInt(static_cast<double>(width) * percent / 100.0), 960, 2560);
        const int targetH =
            std::clamp(juce::roundToInt(static_cast<double>(height) * percent / 100.0), 540, 1440);
        if (editor->getWidth() != targetW || editor->getHeight() != targetH)
            editor->setSize(targetW, targetH);
    }
}

void SpaceItEditor::Panel::applyRendererMode(RendererMode mode)
{
    selectedRenderer = mode;
    drawer.syncRendererMode(mode);
    applyRendererToPeer();
}

void SpaceItEditor::Panel::applyRendererToPeer()
{
    auto *editor = getParentComponent();
    auto *peer = editor != nullptr ? editor->getPeer() : getPeer();
    if (peer == nullptr)
        return;

    const auto engines = peer->getAvailableRenderingEngines();
    int swIdx = 0;
    int d2dIdx = -1;
    for (int i = 0; i < engines.size(); ++i)
    {
        if (engines[i].containsIgnoreCase("Software"))
            swIdx = i;
        else if (engines[i].containsIgnoreCase("Direct2D"))
            d2dIdx = i;
    }
    const int target = (selectedRenderer == RendererMode::software) ? swIdx : (d2dIdx >= 0 ? d2dIdx : swIdx);
    if (target >= 0 && target < engines.size() && peer->getCurrentRenderingEngine() != target)
        peer->setCurrentRenderingEngine(target);
}

void SpaceItEditor::Panel::showSettings(bool show)
{
    if (drawerOpen == show)
        return;
    drawerOpen = show;
    settings.setToggleState(show, juce::dontSendNotification);
    tooltip.hide();
    for (auto &knob : knobs)
    {
        knob->endDrag();
        knob->hideReadout();
        knob->setEnabled(!show);
    }
    lowSlope.setEnabled(!show);
    highSlope.setEnabled(!show);
    key.setEnabled(!show);
    for (auto *control : {&stereo, &freeze, &delta, &listen, &bypass})
        control->setEnabled(!show);
    drawer.setEnabled(show);
    if (show)
    {
        if (cache.isActive())
            drawer.syncAssets(true);
        drawer.resetNotice();
        dimBackdrop.setVisible(true);
        drawerViewport.setVisible(true);
        drawer.setVisible(true);
        settings.toFront(false);
        tooltip.toFront(false);
        if (isShowing())
            drawer.grabInitialFocus();
        updateSubscription(false);
    }
    else
    {
        drawer.clearInteractions();
        if (isShowing())
            settings.grabKeyboardFocus();
        updateSubscription(isShowing());
    }

    advanceDrawer(0.0);
}

void SpaceItEditor::Panel::updateTooltip(Clock::time_point now)
{
    if (hoveredControl == nullptr || !isShowing() || !isVisible() || !hoveredControl->isVisible() ||
        !hoveredControl->isEnabled() || (hoveredControl == &key && key.isHandleHoveredOrDragging()))
    {
        tooltip.hide();
        return;
    }
    for (const auto &knob : knobs)
        if (knob->isDragging())
        {
            tooltip.hide();
            return;
        }
    if (drawer.anyAdvancedDragging())
    {
        tooltip.hide();
        return;
    }
    const double hoverMs = std::chrono::duration<double, std::milli>(now - hoverMovedAt).count();
    if (hoverMs < 400.0)
        return;

    juce::String tip;
    juce::Component *ownerComponent = nullptr;
    for (auto *c = hoveredControl; c != nullptr && c != this && tip.isEmpty(); c = c->getParentComponent())
    {
        if (const auto *knob = dynamic_cast<const SpaceKnob *>(c))
            tip = knob->tooltipText();
        else if (const auto *sw = dynamic_cast<const Switch *>(c))
            tip = sw->tooltipText();
        else if (const auto *sl = dynamic_cast<const SlopeSelector *>(c))
            tip = sl->tooltipText();
        else if (const auto *ag = dynamic_cast<const AnalysisGraph *>(c))
            tip = ag->tooltipText();
        if (tip.isNotEmpty())
            ownerComponent = c;
    }

    if (tip.isEmpty() || ownerComponent == nullptr)
        tooltip.hide();
    else
        tooltip.show(tip, lastPointerPos, getLocalArea(ownerComponent, ownerComponent->getLocalBounds()));
}

void SpaceItEditor::Panel::updateSwitches()
{
    settings.setModified(drawer.differsFromDefaults());
    const auto freezeState = owner.getFreezeStatus();
    freeze.setArmed(freezeState == dsp::FreezeStatus::pending);
    freeze.setToggleState(freezeState != dsp::FreezeStatus::live, juce::dontSendNotification);
    const auto monitor = owner.getMonitorMode();
    delta.setToggleState(monitor == dsp::MonitorMode::delta, juce::dontSendNotification);
    listen.setToggleState(monitor == dsp::MonitorMode::listenSC, juce::dontSendNotification);
}

void SpaceItEditor::Panel::advanceDrawer(double step)
{
    const auto target = drawerOpen ? 1.0f : 0.0f;
    const auto increment = static_cast<float>(step / 0.18);
    drawerPosition =
        reduced ? target : drawerPosition + juce::jlimit(-increment, increment, target - drawerPosition);
    const auto remaining = 1.0f - drawerPosition;
    const auto eased = 1.0f - remaining * remaining * remaining;
    const int offsetX =
        SettingsDrawer::drawerWidth - juce::roundToInt(static_cast<float>(SettingsDrawer::drawerWidth) * eased);
    drawer.setTopLeftPosition(offsetX, 0);
    drawer.setSettingsButtonPress(settings.currentPressProgress());
    dimBackdrop.setDrawerState(
        {.progress = drawerPosition, .leadingPanelX = SettingsDrawer::panelLeft + offsetX});
    const bool visible = drawerOpen || drawerPosition > 0.0f;
    drawerViewport.setVisible(visible);
    drawer.setVisible(visible);
    dimBackdrop.setVisible(visible);
}
} // namespace spaceit::ui
