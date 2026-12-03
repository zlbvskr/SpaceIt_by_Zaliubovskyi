// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (c) 2026 Roman Zaliubovskyi

#pragma once

#include "ResponsePlot.h"
#include "SpectrumAnalyzer.h"
#include "assets/AssetCache.h"
#include "dsp/EditorAnalysisFrame.h"

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include <memory>
#include <cstdint>
#include <span>
#include <vector>

namespace spaceit::ui
{
class AnalysisGraph final : public juce::Component
{
  public:
    AnalysisGraph(const skin::AssetCache &, bool output);
    ~AnalysisGraph() override;

    struct FilterParameters
    {
        juce::RangedAudioParameter *lowCut;
        juce::RangedAudioParameter *highCut;
        juce::RangedAudioParameter *lowSlope;
        juce::RangedAudioParameter *highSlope;
    };

    struct AudioBlock
    {
        SpectrumAnalyzer::Lanes primary;
        SpectrumAnalyzer::Lanes dry{};
        std::size_t sampleCount;
        double sampleRateHz;
        bool stereo;
    };

    void setFilterParameters(const FilterParameters &);
    void syncFilterParameters();

    // Pushes live sample-aligned audio blocks into the 4096-pt Hann FFT analyzers (75% overlap, 1024-sample
    // hop) and commits a new waterfall history layer at the 30 Hz cadence when due.
    void pushAudioSamples(const AudioBlock &, bool forceCommit = false);

    void setFrame(const dsp::EditorAnalysisFrame &, double seconds, bool reducedMotion);
    void updateTime(double seconds);
    void clear();
    void seedPreview();

    void setTooltipText(juce::String text) { tooltipString = std::move(text); }
    [[nodiscard]] const juce::String &tooltipText() const noexcept { return tooltipString; }

    [[nodiscard]] bool isHandleHoveredOrDragging() const noexcept
    {
        return hoveredHandle != Handle::none || activeHandle != Handle::none;
    }

    void paint(juce::Graphics &) override;
    void resized() override;
    void mouseMove(const juce::MouseEvent &) override;
    void mouseExit(const juce::MouseEvent &) override;
    void mouseDown(const juce::MouseEvent &) override;
    void mouseDrag(const juce::MouseEvent &) override;
    void mouseUp(const juce::MouseEvent &) override;
    void mouseDoubleClick(const juce::MouseEvent &) override;

  private:
    [[nodiscard]] juce::Path makeSmallTextPath(const juce::String &, float fontSize,
                                               float tracking = 0.06f) const;
    class Accessibility;
    enum class Handle : std::uint8_t
    {
        none,
        low,
        high
    };

    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;
    void updateDisplayModes(const dsp::AnalysisFrame &);
    void updateAttenuation(const dsp::AnalysisFrame &);
    void pushHistoryIfDue();
    struct Ribbon;
    struct RibbonSpline;
    void buildRibbonFromCurve(const SpectrumAnalyzer::CurveDb &curve, double seconds, bool reducedMotion);
    static void sampleRibbon(Ribbon &, const RibbonSpline &) noexcept;
    void buildRibbonSkirt(const RibbonSpline &, const juce::Rectangle<float> &plot);
    void buildRibbonStrokes(const RibbonSpline &, const SpectrumAnalyzer::CurveDb &,
                            const juce::Rectangle<float> &plot);
    void rebuildGhostPath();
    void makeCurtain(const ResponsePlot::Points &);
    void buildCurtainStroke(const ResponsePlot::Points &, const juce::Rectangle<float> &plot);
    void placePeakReadout(const juce::Rectangle<float> &plot);
    void placeLabels();
    void rebuildStaticCaches(int targetScale);
    void resizeWaterfallStorage(const juce::Rectangle<float> &);
    static void drawGlass(juce::Graphics &, const juce::Rectangle<float> &);
    static void drawReflection(juce::Graphics &, const juce::Rectangle<float> &);
    void drawLevelAxis(juce::Graphics &, const juce::Rectangle<float> &plot, float rightEdge) const;
    void drawFrequencyAxis(juce::Graphics &, const juce::Rectangle<float> &windowBounds,
                           const juce::Rectangle<float> &plot) const;
    void paintBackground(juce::Graphics &g, float screenOpacity);
    void paintHistoricalRibbons(juce::Graphics &g, const juce::Rectangle<float> &plot);
    void paintSpectrum(juce::Graphics &g, const juce::Rectangle<float> &plot, float screenOpacity);
    struct CutoffColumns
    {
        float low;
        float high;
    };

    void paintKeyRangeShade(juce::Graphics &g, const juce::Rectangle<float> &plot, CutoffColumns,
                            float opacity);
    void paintAttenuation(juce::Graphics &g, float screenOpacity);
    void paintKeyEdgeLines(juce::Graphics &g, const juce::Rectangle<float> &plot, CutoffColumns, float opacity);
    void paintReadouts(juce::Graphics &g, const juce::Rectangle<float> &plot, float screenOpacity);
    void paintHandles(juce::Graphics &g, float screenOpacity);
    void paintGlare(juce::Graphics &g);
    void paintCaptions(juce::Graphics &g, float screenOpacity);
    [[nodiscard]] bool showsAttenuation() const noexcept;
    void rebuildWaterfallCache();
    void rebuildFilterVisuals();
    void rebuildSlopeCurve(const juce::Rectangle<float> &plot);
    void updateChip();
    [[nodiscard]] Handle hitTestHandle(juce::Point<float> pos) const noexcept;
    [[nodiscard]] float xForFrequency(double hz) const noexcept;
    [[nodiscard]] double frequencyForX(float x) const noexcept;
    [[nodiscard]] float yForDb(double db) const noexcept;
    [[nodiscard]] juce::AffineTransform ribbonTransform(std::size_t age) const noexcept;
    [[nodiscard]] juce::Rectangle<float> plotBounds() const noexcept;

    static constexpr std::size_t historySize = 48;
    struct WaterfallLayer;
    struct WaterfallColumn;
    struct WaterfallViewport;
    [[nodiscard]] WaterfallLayer placeWaterfallLayer(std::size_t age, const WaterfallViewport &);
    void rasterizeWaterfallColumns(juce::Image::BitmapData &, std::span<const WaterfallLayer>,
                                   float skirtAlpha);

    static constexpr double historyCadenceSeconds = 1.0 / 30.0;
    struct Analyzers;
    struct Ribbon
    {
        static constexpr std::size_t lutSize = 320;
        std::array<float, lutSize> pchipLutY{};
        float minNormY{1.0f}, maxNormY{0.0f};
        double arrival{};
    };

    std::unique_ptr<Analyzers> analyzers;
    std::array<Ribbon, historySize> history;
    std::size_t cursor{}, lineCount{};
    ResponsePlot response;

    // Prebuilt static caches + fast waterfall history compositor cache
    juce::Image staticBgCache;
    juce::Image axesCache;
    juce::Image combinedBgAxesCache;
    juce::Image glareCache;
    juce::Image waterfallCache;
    int cachedScale{1};
    bool cachesValid{};
    bool waterfallDirty{true};
    double wfLastRenderTime{-1.0};
    std::vector<float> wfAccumR, wfAccumG, wfAccumB, wfAccumA, wfRem;
    std::vector<float> wfColY, wfColNy;

    // Prebuilt dynamic & parameter vector paths (rebuilt off paint(), zero paint allocations)
    juce::Path frontSkirt, frontGlowOuter, frontGlowInner, frontStroke, frontActiveSrc, frontOuterHaloSrc;
    juce::Path ghost, slopeCurvePath, lowHatchPath, highHatchPath;
    juce::Path lowHandlePath, highHandlePath, lowHandleStroke, highHandleStroke;
    juce::Path curtainStroke, chipTextPath, peakTextPath;
    juce::Path title, noKeyLabel, frozenLabel, heldLabel, deltaLabel, auditionLabel, stereoLrLabel,
        stereoMsLabel, unitsLabel;
    std::array<juce::Path, 3> curtain;
    juce::Rectangle<float> window, chipRect, peakChipRect, heldBadgeRect;
    juce::Point<float> peakMarkerPos{};
    juce::String tooltipString, chipText, peakCutText;
    const skin::AssetCache &cache;

    juce::RangedAudioParameter *lowCutParam{};
    juce::RangedAudioParameter *highCutParam{};
    juce::RangedAudioParameter *lowSlopeParam{};
    juce::RangedAudioParameter *highSlopeParam{};

    double currentRateHz{48000.0};
    double lowCutHz{20.0}, highCutHz{20000.0};
    int lowSlopeDbOct{24}, highSlopeDbOct{24};
    Handle hoveredHandle{Handle::none}, activeHandle{Handle::none};
    float lastDragX{};
    double dragFreqHz{20.0};
    bool chipVisible{};

    bool isOutput{}, keyActive{}, frozen{}, holding{}, haveGhost{};
    bool bypassed{}, auditioning{}, deltaActive{}, midSide{}, reduced{};
    bool pendingPrimaryHop{}, havePrimarySpectrum{}, haveGhostSpectrum{};
    double lastHistoryPush{-1.0}, time{}, peakCutDb{}, peakCutHz{1000.0};
};
} // namespace spaceit::ui
