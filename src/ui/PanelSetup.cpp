// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (c) 2026 Roman Zaliubovskyi

#include "SpaceItPanel.h"

namespace spaceit::ui
{
using namespace panel_detail;

namespace
{
struct RangeEdgeValues
{
    float opposite;
    float current;
};

float rangeEdge(double proposed, RangeEdgeValues values, bool low)
{
    const auto [opposite, current] = values;
    constexpr double min = 20, max = 20000;
    const auto ratio = std::exp2(1.0 / 16.0) * (1.0 + 4.0 * std::numeric_limits<float>::epsilon());
    if (low)
    {
        if (opposite < min * ratio)
            return current;
        return static_cast<float>(std::clamp(proposed, min, opposite / ratio));
    }
    if (opposite > max / ratio)
        return current;
    return static_cast<float>(std::clamp(proposed, opposite * ratio, max));
}
} // namespace

SpaceItEditor::Panel::Panel(EditorModel &processor)
    : owner(processor), key(cache, false), main(cache, true),
      lowSlope(cache, owner.parameterState(), {.id = "LOWCUT_SLOPE", .title = "Low Cut Slope"}),
      highSlope(cache, owner.parameterState(), {.id = "HIGHCUT_SLOPE", .title = "High Cut Slope"}),
      bypass(cache, {.id = "bypass", .title = "BYPASS"}, true, true),
      settings(cache, {.id = "settings", .title = "SET"}, true, false),
      stereo(cache, {.id = "stereoMode", .title = "STEREO"}, false, false),
      freeze(cache, {.id = "freeze", .title = "FREEZE"}, false, true),
      delta(cache, {.id = "delta", .title = "DELTA"}, false, true),
      listen(cache, {.id = "listenSC", .title = "LISTEN KEY"}, false, true),
      drawer(cache, owner.parameterState()), drawerViewport(drawer), tooltip(cache),
      bypassAttachment(owner.parameterState(), "bypass", bypass),
      stereoAttachment(owner.parameterState(), "stereoMode", stereo)
{
    setComponentID("faceplate");
    setOpaque(true);
    monitorScratch = std::make_unique<MonitorScratch>();
    key.setTooltipText("Sidechain key spectrum (20 Hz-20 kHz dBFS). Drag HP/LP handles to adjust range.");
    main.setTooltipText("Main output spectrum, pre-cut ghost, and applied dynamic EQ cut.");
    {
        auto &apvts = owner.parameterState();
        const AnalysisGraph::FilterParameters filters{.lowCut = apvts.getParameter("rangeLowHz"),
                                                      .highCut = apvts.getParameter("rangeHighHz"),
                                                      .lowSlope = apvts.getParameter("LOWCUT_SLOPE"),
                                                      .highSlope = apvts.getParameter("HIGHCUT_SLOPE")};
        key.setFilterParameters(filters);
        main.setFilterParameters(filters);
    }
    addAndMakeVisible(key);
    addAndMakeVisible(main);

    attachMainKnobs();

    placeSwitchesAndSlopes();

    describeMainSwitches();

    connectPanelActions();

    addChildComponent(tooltip);

    key.setBounds(102, 108, 359, 180);
    main.setBounds(819, 108, 359, 180);

    addMouseListener(this, true);
    setSize(width, height);
}

void SpaceItEditor::Panel::attachMainKnobs()
{
    for (std::size_t i = 0; i < knobs.size(); ++i)
    {
        const auto &p = knobPositions[i];
        auto &knob = knobs[i];
        knob =
            std::make_unique<SpaceKnob>(cache, ControlLabel{.id = p.parameter, .title = p.label}, p.diameter);
        knob->setDrawsShadow(false);
        knob->setTooltipText(p.tooltip);
        knob->setGeometry({.knobY = p.topOffset, .labelY = p.topOffset + p.labelY - p.y});
        knob->setExplicitFocusOrder(static_cast<int>(i) + 1);
        knob->setBounds(p.x - p.inputWidth / 2, p.y - p.topOffset, p.inputWidth,
                        p.topOffset + p.labelY - p.y + 18);
        addAndMakeVisible(*knob);
        auto &state = owner.parameterState();
        attachments[i] =
            std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(state, p.parameter, *knob);
        const auto *parameter = state.getParameter(p.parameter);
        knob->setDoubleClickReturnValue(true, parameter->convertFrom0to1(parameter->getDefaultValue()));
    }

    for (std::size_t i = 1; i <= 2; ++i)
    {
        const auto &state = owner.parameterState();
        const auto *own = state.getRawParameterValue(knobPositions[i].parameter);
        const auto *other = state.getRawParameterValue(knobPositions[3 - i].parameter);
        knobs[i]->limit = [own, other, low = i == 1](double value) {
            return rangeEdge(value, {.opposite = other->load(), .current = own->load()}, low);
        };
    }
}

void SpaceItEditor::Panel::placeSwitchesAndSlopes()
{
    lowSlope.setBounds(179 - 54, 464, 108, 20);
    highSlope.setBounds(346 - 54, 464, 108, 20);
    lowSlope.setExplicitFocusOrder(6);
    highSlope.setExplicitFocusOrder(7);
    addAndMakeVisible(lowSlope);
    addAndMakeVisible(highSlope);

    auto focusOrder = 8;
    for (auto *control : {&bypass, &stereo, &freeze, &delta, &listen})
    {
        control->setExplicitFocusOrder(focusOrder++);
        addAndMakeVisible(*control);
    }

    addChildComponent(dimBackdrop);
    addChildComponent(drawerViewport);
    settings.setExplicitFocusOrder(focusOrder++);
    addAndMakeVisible(settings);

    bypass.setBounds(154 - 60, 510, 120, 174);
    stereo.setBounds(410 - 64, 510, 128, 174);
    freeze.setBounds(563 - 64, 510, 128, 174);
    delta.setBounds(717 - 64, 510, 128, 174);
    listen.setBounds(870 - 64, 510, 128, 174);
    settings.setBounds(1126 - 60, 510, 120, 174);
}

void SpaceItEditor::Panel::describeMainSwitches()
{
    bypass.setDescription("Bypass processing and output the original signal.");
    bypass.setTooltipText("Ramps output to dry in 10 ms (host bypass applies immediately).");
    settings.setDescription("Open or close the in-window settings drawer.");
    settings.setTooltipText("Opens the SET drawer for ADVANCED controls, APP preferences, and GUIDE.");
    stereo.setDescription("Switch between linked left/right and mid/side.");
    stereo.setTooltipText("Selects L/R or orthonormal M/S processing domain for asymmetric FOCUS.");
    freeze.setDescription("Capture or release the current sidechain reduction.");
    freeze.setTooltipText("Arms and holds the active detector activity profile across frequency.");
    delta.setDescription("Audition the audio removed by processing.");
    delta.setTooltipText("Auditions the removed signal (dry minus normal wet).");
    listen.setDescription("Audition the filtered sidechain.");
    listen.setTooltipText("Auditions the selected key signal through the LOW CUT / HIGH CUT preview filter.");
}

void SpaceItEditor::Panel::connectPanelActions()
{
    settings.onClick = [this] { showSettings(!drawerOpen); };
    drawer.setOnRequestClose([this] { showSettings(false); });
    freeze.onClick = [this] { owner.requestFreeze(freeze.getToggleState()); };
    delta.onClick = [this] {
        owner.requestMonitor(delta.getToggleState() ? dsp::MonitorMode::delta : dsp::MonitorMode::normal);
        updateSwitches();
    };
    listen.onClick = [this] {
        owner.requestMonitor(listen.getToggleState() ? dsp::MonitorMode::listenSC : dsp::MonitorMode::normal);
        updateSwitches();
    };
    drawer.setOnReduceMotionChanged([this](bool enabled) { reduced = enabled; });
    drawer.setOnUiScaleSelected([this](int percent) { applyUiScale(percent); });
    drawer.setOnRendererModeSelected([this](RendererMode mode) { applyRendererMode(mode); });
}

SpaceItEditor::Panel::~Panel()
{
    removeMouseListener(this);
    updateSubscription(false);
    for (const auto &knob : knobs)
        knob->endDrag();
    drawer.clearInteractions();
    owner.requestMonitor(dsp::MonitorMode::normal);
}

void SpaceItEditor::Panel::useAssets(bool active)
{
    if (cache.isActive() != active)
    {
        cache.setActive(active);
        drawer.syncAssets(active && (drawerOpen || drawerPosition > 0.0f));
        for (auto &knob : knobs)
            knob->syncAssets(active);
        repaint();
    }
}

void SpaceItEditor::Panel::updateSubscription(bool visible)
{
    if (visible && !drawerOpen)
    {
        if (activity == 0)
        {
            key.clear();
            main.clear();
            haveAnalysis = false;
            activity = owner.openAnalysis(true);
            monitorTap = owner.openMonitorStreams();
        }
    }
    else if (activity != 0)
    {
        owner.closeAnalysis(std::exchange(activity, 0));
        owner.closeMonitorStreams(std::exchange(monitorTap, 0));
    }
}

void SpaceItEditor::Panel::update()
{
    const auto now = Clock::now();
    const auto elapsed = std::chrono::duration<double>(now - start).count();
    const auto rawStep = std::max(0.0, elapsed - lastUpdate);
    const auto step = std::min(rawStep, 0.1);
    const auto readoutStep = std::min(rawStep, 0.25);
    lastUpdate = elapsed;
    updateSwitches();
    lowSlope.syncFromParameter();
    highSlope.syncFromParameter();
    key.syncFilterParameters();
    main.syncFilterParameters();
    knobs[0]->setDimmed(bypass.getToggleState());
    for (auto *control : {&bypass, &settings, &stereo, &freeze, &delta, &listen})
        control->advance(step, reduced);
    advanceDrawer(step);
    for (auto &knob : knobs)
        knob->advanceReadout(reduced, readoutStep);
    if (drawerOpen || drawerPosition > 0.0f)
        drawer.updateReadouts(reduced, readoutStep);
    updateTooltip(now);
    syncStreams(elapsed);
}
} // namespace spaceit::ui
