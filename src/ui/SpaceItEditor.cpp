// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (c) 2026 Roman Zaliubovskyi

#include "SpaceItPanel.h"

namespace spaceit::ui
{
using panel_detail::height;
using panel_detail::width;

void SpaceItEditor::Visibility::componentVisibilityChanged()
{
    owner.updateActivity();
    if (owner.isShowing() && !owner.nativeWindowIsVisible())
    {
        const juce::Component::SafePointer<SpaceItEditor> editor(&owner);
        juce::MessageManager::callAsync([editor] {
            if (editor != nullptr)
                editor->updateActivity();
        });
    }
}

SpaceItEditor::SpaceItEditor(juce::AudioProcessor &owner, EditorModel &model)
    : AudioProcessorEditor(owner), panel(std::make_unique<Panel>(model)), visibility(*this)
{
    setName(owner.getName());
    setTitle("SpaceIt");
    setOpaque(true);
    addAndMakeVisible(*panel);
    setFocusContainerType(FocusContainerType::keyboardFocusContainer);
    setResizable(true, false);
    setResizeLimits(960, 540, 2560, 1440);
    getConstrainer()->setFixedAspectRatio(16.0 / 9.0);
    setSize(width, height);
}

SpaceItEditor::~SpaceItEditor()
{
    stopTimer();
    panel->updateSubscription(false);
}

void SpaceItEditor::resized()
{
    panel->setTransform(juce::AffineTransform::scale(static_cast<float>(getWidth()) / width,
                                                     static_cast<float>(getHeight()) / height));
    panel->syncHostResizePercent(getWidth());
}

void SpaceItEditor::setScaleFactor(float scale)
{
    AudioProcessorEditor::setScaleFactor(scale);
    updateActivity();
}

bool SpaceItEditor::keyPressed(const juce::KeyPress &key)
{
    if (key.getKeyCode() == juce::KeyPress::escapeKey && panel->settingsAreOpen())
    {
        panel->showSettings(false);
        return true;
    }
    return false;
}

juce::Image SpaceItEditor::capturePreview(bool showDrawer, juce::Point<int> canvas)
{
    return panel->capture(showDrawer, canvas);
}

juce::Image SpaceItEditor::captureLiveSnapshot(juce::Point<int> canvas)
{
    return panel->captureLive(canvas);
}

void SpaceItEditor::advanceForTest(double seconds)
{
    panel->advanceForTest(seconds);
}

void SpaceItEditor::setLiveStreamActiveForTest(bool active)
{
    panel->useAssets(active);
    panel->updateSubscription(active);
}

bool SpaceItEditor::nativeWindowIsVisible() const
{
    if (!isShowing())
        return false;
#if JUCE_WINDOWS
    if (auto *window = static_cast<HWND>(getWindowHandle()))
    {
        const auto root = GetAncestor(window, GA_ROOT);
        return IsWindowVisible(window) != 0 && (root == nullptr || IsIconic(root) == 0);
    }
#endif
    return true;
}

void SpaceItEditor::updateActivity()
{
    const auto visible = nativeWindowIsVisible();
    if (visible && getPeer() != nullptr)
    {
        panel->useAssets(true);
        panel->applyRendererToPeer();
    }
    panel->updateSubscription(visible);
    const int rate = visible                                                                      ? 60
                     : getPeer() != nullptr && isVisible() && getTopLevelComponent()->isVisible() ? 5
                                                                                                  : 0;
    if (rate != timerRate)
    {
        timerRate = rate;
        if (rate != 0)
            startTimerHz(rate);
        else
            stopTimer();
    }
}

void SpaceItEditor::timerCallback()
{
    updateActivity();
    if (nativeWindowIsVisible())
        panel->update();
}
} // namespace spaceit::ui
