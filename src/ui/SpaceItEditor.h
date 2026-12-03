// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (c) 2026 Roman Zaliubovskyi

#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <memory>

namespace spaceit::ui
{
class EditorModel;

class SpaceItEditor final : public juce::AudioProcessorEditor, private juce::Timer
{
  public:
    SpaceItEditor(juce::AudioProcessor &, EditorModel &);
    ~SpaceItEditor() override;
    void resized() override;
    void setScaleFactor(float scale) override;
    bool keyPressed(const juce::KeyPress &) override;
    [[nodiscard]] juce::Image capturePreview(bool showDrawer = false, juce::Point<int> canvas = {1280, 720});
    [[nodiscard]] juce::Image captureLiveSnapshot(juce::Point<int> canvas = {1280, 720});
    void advanceForTest(double seconds);
    void setLiveStreamActiveForTest(bool active);

  private:
    class Panel;
    class Visibility final : public juce::ComponentMovementWatcher
    {
      public:
        explicit Visibility(SpaceItEditor &editor) : ComponentMovementWatcher(&editor), owner(editor) {}
        void componentMovedOrResized(bool, bool) override { owner.updateActivity(); }
        void componentPeerChanged() override { componentVisibilityChanged(); }
        void componentVisibilityChanged() override;

      private:
        SpaceItEditor &owner;
    };

    void timerCallback() override;
    void updateActivity();
    [[nodiscard]] bool nativeWindowIsVisible() const;

    std::unique_ptr<Panel> panel;
    int timerRate{};
    Visibility visibility;
};
} // namespace spaceit::ui
