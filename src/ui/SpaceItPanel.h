// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (c) 2026 Roman Zaliubovskyi

#pragma once

#include "SpaceItEditor.h"

#include "AnalysisGraph.h"
#include "EngravingRenderer.h"
#include "SettingsDrawer.h"
#include "SpaceKnob.h"
#include "assets/FaceplateDrawing.h"
#include "dsp/BandDetector.h"
#include "EditorModel.h"

#if JUCE_WINDOWS
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <limits>
#include <string>
#include <utility>

#include "PanelLayout.h"
#include "PanelDrawerBackdrop.h"
#include "PanelSlopeSelector.h"
#include "PanelSwitch.h"

namespace spaceit::ui
{
class SpaceItEditor::Panel final : public juce::Component
{
  public:
    explicit Panel(EditorModel &processor);

    ~Panel() override;

    void mouseMove(const juce::MouseEvent &event) override;

    void mouseDown(const juce::MouseEvent &) override;

    void mouseExit(const juce::MouseEvent &event) override;

    void paint(juce::Graphics &graphics) override;

    void useAssets(bool active);

    void updateSubscription(bool visible);

    void update();

    void syncHostResizePercent(int widthPx);

    void applyUiScale(int percent);

    void applyRendererMode(RendererMode mode);

    void applyRendererToPeer();

    void showSettings(bool show);

    [[nodiscard]] bool settingsAreOpen() const noexcept { return drawerOpen; }

    juce::Image captureLive(juce::Point<int> canvas);

    void advanceForTest(double seconds);

    juce::Image capture(bool showDrawer, juce::Point<int> canvas);

  private:
    void attachMainKnobs();
    void placeSwitchesAndSlopes();
    void describeMainSwitches();
    void connectPanelActions();

    void syncStreams(double elapsed);
    bool readMonitorBatches();
    void unpackMonitorFrames(std::size_t count);
    void pushMonitorRuns(std::span<const MonitorSampleFrame>, MonitorStreamFormat);

    void updateTooltip(panel_detail::Clock::time_point now);

    void updateSwitches();

    void advanceDrawer(double step);

    EditorModel &owner;
    skin::AssetCache cache;
    AnalysisGraph key, main;
    panel_detail::SlopeSelector lowSlope, highSlope;
    panel_detail::Switch bypass, settings, stereo, freeze, delta, listen;
    panel_detail::DimBackdrop dimBackdrop;
    SettingsDrawer drawer;
    panel_detail::DrawerViewport drawerViewport;
    panel_detail::EngravedTooltip tooltip;
    RendererMode selectedRenderer{RendererMode::automatic};
    juce::AudioProcessorValueTreeState::ButtonAttachment bypassAttachment, stereoAttachment;
    std::array<std::unique_ptr<SpaceKnob>, panel_detail::knobPositions.size()> knobs;
    std::array<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>,
               panel_detail::knobPositions.size()>
        attachments;
    struct MonitorScratch
    {
        std::array<MonitorSampleFrame, 4096> frames{};
        std::array<float, 4096> keyL{}, keyR{}, dryL{}, dryR{}, wetL{}, wetR{};
    };
    std::unique_ptr<MonitorScratch> monitorScratch;
    std::uint64_t activity{}, monitorTap{};
    dsp::EditorAnalysisFrame lastAnalysis;
    const panel_detail::Clock::time_point start = panel_detail::Clock::now();
    panel_detail::Clock::time_point hoverMovedAt{start};
    juce::Point<int> lastPointerPos{};
    juce::Component *hoveredControl{};
    double lastUpdate{};
    float drawerPosition{};
    bool drawerOpen{}, reduced{}, haveAnalysis{};
};
} // namespace spaceit::ui
