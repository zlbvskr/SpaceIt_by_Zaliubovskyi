// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (c) 2026 Roman Zaliubovskyi

#pragma once

#include "SpaceKnob.h"
#include "assets/AssetCache.h"

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include <array>
#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>

namespace spaceit::ui
{
enum class RendererMode : std::uint8_t
{
    automatic = 0,
    software = 1,
    direct2d = 2
};

// Full-height right-hand SET drawer built 100% with custom brushed-metal widgets
// (zero stock JUCE LookAndFeel buttons, toggles, combo boxes, text editors, or scrollbars).
class SettingsDrawer final : public juce::Component
{
  public:
    static constexpr int drawerWidth = 462;
    static constexpr int drawerHeight = 668;
    static constexpr int panelLeft = 760;
    static constexpr int panelTop = 26;

    SettingsDrawer(const skin::AssetCache &assets, juce::AudioProcessorValueTreeState &state);
    ~SettingsDrawer() override;

    void paint(juce::Graphics &) override;
    void resized() override;
    bool keyPressed(const juce::KeyPress &) override;

    void setOnRequestClose(std::function<void()> cb);
    void setOnUiScaleSelected(std::function<void(int)> cb);
    void setOnRendererModeSelected(std::function<void(RendererMode)> cb);
    void setOnReduceMotionChanged(std::function<void(bool)> cb);

    void syncHostResizePercent(int widthPx);
    void syncRendererMode(RendererMode mode);
    void setReduceMotionState(bool enabled);
    void setSettingsButtonPress(float progress) noexcept;

    [[nodiscard]] bool isReduceMotionEnabled() const noexcept;
    [[nodiscard]] bool differsFromDefaults() const noexcept;
    [[nodiscard]] bool anyAdvancedDragging() const noexcept;

    void resetNotice();
    void grabInitialFocus();
    void clearInteractions();
    void syncAssets(bool active);
    void updateReadouts(bool reduceMotion, double stepSeconds = 0.0);

  private:
    class BrushedSteppedSelector;
    class BrushedToggleWithLens;
    class BrushedButton;
    class GuideScrollView;

    void createAdvancedControls();
    void createAppControls();
    void createHelpViews();

    void paintMetalPlate(juce::Graphics &);
    void paintAdvancedSection(juce::Graphics &);
    void paintAppSection(juce::Graphics &);
    void paintGuideAndAbout(juce::Graphics &);

    void showMainControls(bool show);
    void toggleLicenceView();
    void triggerClose();
    void syncValueCache();

    struct KnobSpec
    {
        const char *parameter;
        const char *label;
        const char *tooltip;
        int x;
        int y;
        int labelY;
        int readoutY;
        int diameter;
        int inputWidth;
        int topOffset;
    };

    static constexpr std::array<KnobSpec, 4> advancedSpecs{{
        {"sensitivityDb", "SENSITIVITY", "Sets detector knee bottom threshold (-72.00 to -12.00 dBFS).", 62,
         100, 159, 177, 70, 106, 52},
        {"maxCutDb", "MAX CUT", "Caps per-band requested cut before overlap (1.00-18.00 dB).", 175, 100, 159,
         177, 70, 106, 52},
        {"focus", "FOCUS",
         "Balances dynamic cut across active stereo domain (Left/Right or Mid/Side, -100% to +100%).", 288, 100,
         159, 177, 70, 106, 52},
        {"keySource", "DETECT", "Selects External sidechain bus or Self pre-EQ main input.", 403, 100, 159, 177,
         44, 102, 52},
    }};

    const skin::AssetCache &cache;
    juce::AudioProcessorValueTreeState &apvts;
    juce::Image bakedPlate;

    std::array<std::unique_ptr<SpaceKnob>, advancedSpecs.size()> knobs;
    std::array<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>, advancedSpecs.size()>
        attachments;
    std::array<std::atomic<float> *, advancedSpecs.size()> values{};
    std::array<float, advancedSpecs.size()> defaults{};
    std::array<double, advancedSpecs.size()> cachedReadoutValues{};
    std::array<std::string, advancedSpecs.size()> cachedReadoutTexts{};

    std::unique_ptr<BrushedSteppedSelector> scaleSelector;
    std::unique_ptr<BrushedSteppedSelector> rendererSelector;
    std::unique_ptr<BrushedToggleWithLens> reducedToggle;
    std::unique_ptr<GuideScrollView> guideView;
    std::unique_ptr<GuideScrollView> licenceView;
    std::unique_ptr<BrushedButton> licenceButton;

    juce::Path metalClip;
    juce::FillType metalLighting;
    juce::FillType chamferFill;
    float setPressProgress{};

    std::function<void()> onClose;
    std::function<void(int)> onUiScale;
    std::function<void(RendererMode)> onRenderer;
    std::function<void(bool)> onReduceMotion;
};
} // namespace spaceit::ui
