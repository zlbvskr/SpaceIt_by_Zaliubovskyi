// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (c) 2026 Roman Zaliubovskyi

#include "AnalysisGraphAnalyzers.h"
#include "AnalysisGraphDrawing.h"

namespace spaceit::ui
{
namespace
{
constexpr auto previewRate = 48000.0;

struct PreviewSignals
{
    std::array<float, SpectrumAnalyzer::hopSize> key{};
    std::array<float, SpectrumAnalyzer::hopSize> dry{};
    std::array<float, SpectrumAnalyzer::hopSize> wet{};
    double phase1{}, phase2{}, phase3{};
    std::uint32_t noiseSeed = 0x13572468u;

    void fill(double seconds) noexcept
    {
        const double f1 = 220.0 + 160.0 * std::sin(1.6 * seconds);
        const double f2 = 1080.0 + 360.0 * std::cos(2.0 * seconds);
        const double f3 = 4200.0 + 1200.0 * std::sin(1.2 * seconds + 0.8);
        constexpr double twoPi = juce::MathConstants<double>::twoPi;
        const double d1 = twoPi * f1 / previewRate;
        const double d2 = twoPi * f2 / previewRate;
        const double d3 = twoPi * f3 / previewRate;
        for (std::size_t n = 0; n < key.size(); ++n)
        {
            phase1 += d1;
            phase2 += d2;
            phase3 += d3;
            noiseSeed = noiseSeed * 1664525u + 1013904223u;
            const double white = (static_cast<double>(noiseSeed >> 8) * (1.0 / 8388608.0) - 1.0) * 0.00018;
            const double sKey =
                0.24 * std::sin(phase1) + 0.42 * std::sin(phase2) + 0.16 * std::sin(phase3) + white;
            const double sDry =
                0.28 * std::sin(phase1) + 0.48 * std::sin(phase2) + 0.20 * std::sin(phase3) + white;
            // The wet demo signal attenuates the sweep centred on 1.08 kHz.
            const double sWet =
                0.25 * std::sin(phase1) + 0.14 * std::sin(phase2) + 0.18 * std::sin(phase3) + white;
            key[n] = static_cast<float>(sKey);
            dry[n] = static_cast<float>(sDry);
            wet[n] = static_cast<float>(sWet);
        }
    }
};

dsp::EditorAnalysisFrame previewFrame()
{
    dsp::EditorAnalysisFrame frame;
    frame.sampleRate = previewRate;
    frame.analysis.normalWetWeight = 1.0;
    frame.analysis.mainChannels = 2;
    frame.analysis.validBandCount = dsp::bandCount;
    frame.analysis.keyStatus = dsp::KeyStatus::active;
    for (std::size_t band = 0; band < dsp::bandCount; ++band)
    {
        const double x = static_cast<double>(band) / static_cast<double>(dsp::bandCount - 1);
        const double depth = 0.38 * std::exp(-44.0 * (x - 0.56) * (x - 0.56));
        for (auto &lane : frame.analysis.wetBranches[0].appliedMix)
            lane[band] = -depth;
    }
    return frame;
}
} // namespace

void AnalysisGraph::seedPreview()
{
    if (window.isEmpty())
        resized();

    clear();
    currentRateHz = previewRate;
    analyzers->prepare(previewRate);
    response.prepare(previewRate);
    rebuildFilterVisuals();
    const auto frame = previewFrame();
    keyActive = true;

    PreviewSignals signal;
    // Pre-fill 3072 samples, then sweep through 48 FFT hops with continuous phase.
    for (int hop = -3; hop < static_cast<int>(historySize); ++hop)
    {
        const auto seconds = static_cast<double>(std::max(0, hop)) * historyCadenceSeconds;
        signal.fill(seconds);
        const auto *primary = isOutput ? signal.wet.data() : signal.key.data();
        if (hop < 0)
        {
            analyzers->primary.pushSamples({primary, primary}, SpectrumAnalyzer::hopSize, true);
            analyzers->secondary.pushSamples({signal.dry.data(), signal.dry.data()}, SpectrumAnalyzer::hopSize,
                                             true);
            continue;
        }

        pushAudioSamples({.primary = {primary, primary},
                          .dry = {signal.dry.data(), signal.dry.data()},
                          .sampleCount = SpectrumAnalyzer::hopSize,
                          .sampleRateHz = previewRate,
                          .stereo = true});
        setFrame(frame, 1.0 + seconds, false);
    }
}
} // namespace spaceit::ui
