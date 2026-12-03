// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (c) 2026 Roman Zaliubovskyi

#include "DrawerSelector.h"
#include "DrawerButtons.h"
#include "DrawerGuide.h"

#include <limits>

namespace spaceit::ui
{
using namespace drawer_detail;

// -----------------------------------------------------------------------------
// SettingsDrawer Implementation
// -----------------------------------------------------------------------------
SettingsDrawer::SettingsDrawer(const skin::AssetCache &assets, juce::AudioProcessorValueTreeState &state)
    : cache(assets), apvts(state)
{
    setComponentID("settingsPanel");
    setName("SpaceIt settings");
    setTitle("SpaceIt settings");
    setFocusContainerType(FocusContainerType::keyboardFocusContainer);
    setAccessible(true);

    createAdvancedControls();

    createAppControls();

    createHelpViews();

    const juce::Rectangle<float> plate{0.0f, 0.0f, static_cast<float>(drawerWidth),
                                       static_cast<float>(drawerHeight)};
    metalClip.addRoundedRectangle(plate.reduced(1.0f), 4.0f);
    metalLighting = juce::FillType(juce::ColourGradient{juce::Colours::white.withAlpha(0.06f), 0.0f,
                                                        plate.getY(), juce::Colours::black.withAlpha(0.06f),
                                                        0.0f, plate.getBottom(), false});
    chamferFill =
        juce::FillType(juce::ColourGradient{juce::Colour{0xffe3e6e8}.withAlpha(0.75f), 1.5f, 0.0f,
                                            juce::Colour{0xff7d8288}.withAlpha(0.35f), 5.5f, 0.0f, false});

    syncAssets(cache.isActive());
    setSize(drawerWidth, drawerHeight);
}

void SettingsDrawer::createAdvancedControls()
{
    for (std::size_t i = 0; i < knobs.size(); ++i)
    {
        const auto &p = advancedSpecs[i];
        auto &knob = knobs[i];
        knob =
            std::make_unique<SpaceKnob>(cache, ControlLabel{.id = p.parameter, .title = p.label}, p.diameter);
        knob->setDrawsShadow(false);
        knob->setCompactLabel(true);
        knob->setTooltipText(p.tooltip);
        knob->setGeometry({.knobY = p.topOffset, .labelY = p.topOffset + p.labelY - p.y, .stepped = i == 3});
        knob->setBounds(p.x - p.inputWidth / 2, p.y - p.topOffset, p.inputWidth,
                        p.labelY - p.y + p.topOffset + 18);
        knob->setExplicitFocusOrder(static_cast<int>(i) + 1);
        knob->onValueChange = [this] { syncValueCache(); };
        addAndMakeVisible(*knob);
        attachments[i] =
            std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(apvts, p.parameter, *knob);
        const auto *parameter = apvts.getParameter(p.parameter);
        const auto defaultValue = parameter->convertFrom0to1(parameter->getDefaultValue());
        knob->setDoubleClickReturnValue(true, defaultValue);
        defaults[i] = defaultValue;
        values[i] = apvts.getRawParameterValue(p.parameter);
        cachedReadoutValues[i] = std::numeric_limits<double>::quiet_NaN();
    }
    syncValueCache();
}

void SettingsDrawer::createAppControls()
{
    auto escapeClose = [this] { triggerClose(); };

    scaleSelector = std::make_unique<BrushedSteppedSelector>(
        cache.engraving(), bakedPlate, ControlLabel{.id = "uiScaleSelector", .title = "UI Scale"},
        "Resize plug-in editor scale cleanly across 75%, 100%, 125%, 150%, and 200%.",
        std::vector<juce::String>{"75%", "100%", "125%", "150%", "200%"}, escapeClose);
    scaleSelector->setSelectedIndex(1, false); // 100%
    scaleSelector->setExplicitFocusOrder(5);
    scaleSelector->onChanged = [this](int idx) {
        if (onUiScale && idx >= 0 && idx < static_cast<int>(kUiScaleOptions.size()))
            onUiScale(kUiScaleOptions[static_cast<std::size_t>(idx)]);
    };
    addAndMakeVisible(*scaleSelector);

    rendererSelector = std::make_unique<BrushedSteppedSelector>(
        cache.engraving(), bakedPlate, ControlLabel{.id = "rendererSelector", .title = "Renderer"},
        "Select Auto (GPU when available), Software, or Direct2D rendering backend.",
        std::vector<juce::String>{"AUTO", "SOFTWARE", "DIRECT2D"}, escapeClose);
    rendererSelector->setSelectedIndex(0, false); // AUTO
    rendererSelector->setExplicitFocusOrder(6);
    rendererSelector->onChanged = [this](int idx) {
        if (onRenderer)
            onRenderer(static_cast<RendererMode>(std::clamp(idx, 0, 2)));
    };
    addAndMakeVisible(*rendererSelector);

    reducedToggle = std::make_unique<BrushedToggleWithLens>(cache, escapeClose);
    reducedToggle->setExplicitFocusOrder(7);
    reducedToggle->onClick = [this] {
        if (onReduceMotion)
            onReduceMotion(reducedToggle->getToggleState());
    };
    addAndMakeVisible(*reducedToggle);
}

void SettingsDrawer::createHelpViews()
{
    auto escapeClose = [this] { triggerClose(); };
    const juce::String guideCopy =
        "SpaceIt is a sidechain dynamic EQ. Put it on the track to carve, route the competing signal to the "
        "auxiliary "
        "sidechain bus with DETECT set to External, or choose Self to use the dry program input as the key.\n\n"
        "Raise SPACE for deeper cut depth (0% renders exact dry audio). LOW CUT and HIGH CUT set the frequency "
        "range "
        "for both the multiband key detector and LISTEN KEY preview; their 12, 24, or 48 dB/oct detection "
        "slopes shape "
        "only the key detector.\n\n"
        "SENSITIVITY (Sensitivity Threshold) sets the dBFS floor where detection begins; MAX CUT caps per-band "
        "cut depth; "
        "ATTACK and RELEASE shape envelope timing. STEREO switches asymmetric FOCUS cut between L/R and M/S "
        "(identical when "
        "centered or mono). FREEZE captures active shapes; DELTA solos removed audio; LISTEN KEY auditions "
        "filtered key.";

    guideView = std::make_unique<GuideScrollView>(
        cache.engraving(), bakedPlate, ControlLabel{.id = "settingsHelp", .title = "How SpaceIt works"},
        guideCopy, escapeClose);
    guideView->setExplicitFocusOrder(8);
    addAndMakeVisible(*guideView);

    licenceButton = std::make_unique<BrushedButton>(
        cache.engraving(), bakedPlate, ControlLabel{.id = "licenseNotice", .title = "Typeface licence"},
        escapeClose);
    licenceButton->setTitle("About and typeface licence");
    licenceButton->setDescription(
        "Read the Cormorant Garamond, Pinyon Script SIL OFL, and dependency notices.");
    licenceButton->setExplicitFocusOrder(9);
    licenceButton->onClick = [this] { toggleLicenceView(); };
    addAndMakeVisible(*licenceButton);

    const juce::String allNotices =
        "SPACEIT THIRD-PARTY LICENCES & NOTICES\n\n"
        "Cormorant Garamond Light & Pinyon Script Regular - SIL Open Font License 1.1\n\n" +
        skin::typefaceNotice() + "\n\n" + skin::signatureTypefaceNotice() + "\n\n" +
        "JUCE 9.0.6 (pinned commit 654bdbc7a9db0dae90849b44abe91f339e9f0768)\n" +
        "Copyright (c) Raw Material Software Limited (AGPLv3 / JUCE 9 Commercial Licence)\n\n" +
        "Steinberg VST3 SDK 3.8.0 (MIT License - Copyright 2025 Steinberg Media Technologies GmbH)\n\n" +
        "libwebp 1.6.0 (BSD-3-Clause License - Google LLC)";

    licenceView = std::make_unique<GuideScrollView>(
        cache.engraving(), bakedPlate,
        ControlLabel{.id = "licenceScrollView", .title = "Typeface SIL Open Font Licenses"}, allNotices,
        escapeClose);
    licenceView->setExplicitFocusOrder(1);
    addChildComponent(*licenceView);
}

void SettingsDrawer::syncAssets(bool active)
{
    if (active && cache.image(skin::Asset::cabinet).isValid())
    {
        if (!bakedPlate.isValid())
            bakedPlate = buildSeamlessBrushedPlate(cache, {drawerWidth, drawerHeight});
        if (guideView)
            guideView->ensureWrapped();
        if (licenceView && licenceView->isVisible())
            licenceView->ensureWrapped();
    }
    else if (!active)
    {
        bakedPlate = {};
    }
    for (auto &knob : knobs)
        if (knob)
            knob->syncAssets(active);
}

SettingsDrawer::~SettingsDrawer() = default;

void SettingsDrawer::setOnRequestClose(std::function<void()> cb)
{
    onClose = std::move(cb);
}
void SettingsDrawer::setOnUiScaleSelected(std::function<void(int)> cb)
{
    onUiScale = std::move(cb);
}
void SettingsDrawer::setOnRendererModeSelected(std::function<void(RendererMode)> cb)
{
    onRenderer = std::move(cb);
}
void SettingsDrawer::setOnReduceMotionChanged(std::function<void(bool)> cb)
{
    onReduceMotion = std::move(cb);
}

void SettingsDrawer::syncHostResizePercent(int widthPx)
{
    const int pct = static_cast<int>(std::lround(100.0 * static_cast<double>(widthPx) / 1280.0));
    int nearestIdx = 1;
    int bestDiff = std::abs(pct - kUiScaleOptions[1]);
    bool exactPreset = false;
    for (std::size_t i = 0; i < kUiScaleOptions.size(); ++i)
    {
        const int d = std::abs(pct - kUiScaleOptions[i]);
        if (d < bestDiff)
        {
            bestDiff = d;
            nearestIdx = static_cast<int>(i);
        }
        if (d == 0)
            exactPreset = true;
    }
    if (exactPreset)
        scaleSelector->setSelectedIndex(nearestIdx, false);
    else
        scaleSelector->setCustomDisplayLabel(juce::String(pct) + "%", nearestIdx);
}

void SettingsDrawer::syncRendererMode(RendererMode mode)
{
    rendererSelector->setSelectedIndex(static_cast<int>(mode), false);
}

void SettingsDrawer::setReduceMotionState(bool enabled)
{
    reducedToggle->syncInstant(enabled);
}

void SettingsDrawer::setSettingsButtonPress(float progress) noexcept
{
    const float clamped = std::clamp(progress, 0.0f, 1.0f);
    if (std::abs(clamped - setPressProgress) > 1e-4f)
    {
        setPressProgress = clamped;
        repaint();
    }
}

bool SettingsDrawer::isReduceMotionEnabled() const noexcept
{
    return reducedToggle->getToggleState();
}
bool SettingsDrawer::differsFromDefaults() const noexcept
{
    for (std::size_t i = 0; i < values.size(); ++i)
        if (values[i] != nullptr &&
            std::abs(values[i]->load(std::memory_order_relaxed) - defaults[i]) > 0.00001f)
            return true;
    return false;
}

bool SettingsDrawer::anyAdvancedDragging() const noexcept
{
    for (const auto &knob : knobs)
        if (knob && knob->isDragging())
            return true;
    return false;
}

void SettingsDrawer::showMainControls(bool show)
{
    for (auto &knob : knobs)
        knob->setVisible(show);
    scaleSelector->setVisible(show);
    rendererSelector->setVisible(show);
    reducedToggle->setVisible(show);
    guideView->setVisible(show);
}

void SettingsDrawer::toggleLicenceView()
{
    const bool show = !licenceView->isVisible();
    licenceView->setVisible(show);
    licenceButton->setCaption(show ? "Back to settings" : "Typeface licence",
                              show ? "Back to settings" : "About and typeface licence");
    if (show)
        clearInteractions();
    showMainControls(!show);
    resized();
    if (show)
        licenceView->ensureWrapped();
    else
        guideView->ensureWrapped();
    if (show)
        licenceView->grabKeyboardFocus();
    else
        licenceButton->grabKeyboardFocus();
    repaint();
}

void SettingsDrawer::resetNotice()
{
    licenceView->setVisible(false);
    showMainControls(true);
    licenceButton->setCaption("Typeface licence", "About and typeface licence");
    resized();
    if (guideView)
        guideView->ensureWrapped();
}

void SettingsDrawer::syncValueCache()
{
    bool updated = false;
    for (std::size_t i = 0; i < knobs.size(); ++i)
    {
        if (!knobs[i])
            continue;
        const double val = knobs[i]->getValue();
        if (val != cachedReadoutValues[i])
        {
            cachedReadoutValues[i] = val;
            cachedReadoutTexts[i] = NumberFormatter::formatParameter(advancedSpecs[i].parameter, val);
            updated = true;
        }
    }
    if (updated)
        repaint();
}

void SettingsDrawer::grabInitialFocus()
{
    if (!licenceView->isVisible() && knobs.front())
        knobs.front()->grabKeyboardFocus();
    else if (licenceView->isVisible())
        licenceView->grabKeyboardFocus();
}

void SettingsDrawer::clearInteractions()
{
    for (auto &knob : knobs)
    {
        if (knob)
        {
            knob->endDrag();
            knob->hideReadout();
        }
    }
}

void SettingsDrawer::updateReadouts(bool reduceMotion, double stepSeconds)
{
    syncValueCache();
    for (auto &knob : knobs)
        if (knob)
            knob->advanceReadout(reduceMotion, stepSeconds);
    if (reducedToggle)
        reducedToggle->advance(stepSeconds, reduceMotion);
}

void SettingsDrawer::triggerClose()
{
    if (onClose)
        onClose();
}
} // namespace spaceit::ui
