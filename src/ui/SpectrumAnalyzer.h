// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (c) 2026 Roman Zaliubovskyi

#pragma once

#include <array>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <span>

namespace spaceit::ui
{
class SpectrumAnalyzer
{
  public:
    static constexpr std::size_t fftSize = 4096;
    static constexpr std::size_t hopSize = 1024; // 75% overlap
    static constexpr std::size_t numBins = fftSize / 2 + 1;
    static constexpr std::size_t nodeCount = 193;
    static constexpr double minHz = 20.0;
    static constexpr double maxHz = 20000.0;
    static constexpr double floorDb = -90.0;
    static constexpr double ceilDb = 0.0;

    using CurveDb = std::array<double, nodeCount>;

    struct Lanes
    {
        const float *left{};
        const float *right{};
    };

    struct SlopeQuery
    {
        struct Edge
        {
            double cutoffHz;
            int slopeDbOct;
        };

        double sampleRate;
        double frequencyHz;
        Edge low;
        Edge high;
    };

    struct PchipNodes
    {
        std::span<const double> x;
        std::span<const double> y;
    };

    SpectrumAnalyzer() noexcept;

    void prepare(double sampleRate) noexcept;
    void reset() noexcept;

    // Appends stereo samples; executes a 4096-pt Hann FFT every 1024-sample hop
    // and updates currentCurveDb(). Returns the number of hops executed.
    std::size_t pushSamples(Lanes, std::size_t count, bool stereoInput) noexcept;

    [[nodiscard]] const CurveDb &currentCurveDb() const noexcept { return smoothedDb; }
    [[nodiscard]] const CurveDb &nodeFrequenciesHz() const noexcept { return staticTables().frequencies; }

    // Pure math helpers also exposed for testing & MonitorRenderer.
    [[nodiscard]] static double frequencyForNormalizedX(double normX) noexcept;
    [[nodiscard]] static double normalizedXForFrequency(double hz) noexcept;
    [[nodiscard]] static double normalizedYForDb(double db) noexcept;
    [[nodiscard]] static double detectionSlopeDb(const SlopeQuery &) noexcept;

    // Fritsch-Carlson monotonic cubic Hermite tangent computation (C^1, zero overshoot).
    static void computePchipSlopes(PchipNodes, std::span<double> slopes) noexcept;

  private:
    struct BandWeightRange
    {
        std::size_t startBin{};
        std::size_t endBin{};
    };

    struct BandPower
    {
        double centerHz;
        double bandwidthHz;
        double binHz;
    };

    struct StaticTables
    {
        std::array<double, fftSize> window{};
        CurveDb frequencies{};
        std::array<double, nodeCount> bandLo{};
        std::array<double, nodeCount> bandHi{};
        double powerNormDivisor{1.0};
    };

    static const StaticTables &staticTables() noexcept;

    void runFft() noexcept;
    void calculateBinPower(const StaticTables &) noexcept;
    void updateCurve(const StaticTables &) noexcept;
    [[nodiscard]] double wideBandPower(const BandPower &, BandWeightRange) const noexcept;
    [[nodiscard]] double narrowBandPower(const BandPower &) const noexcept;
    void rebuildWeights() noexcept;

    std::array<double, fftSize> ringL{};
    std::array<double, fftSize> ringR{};
    std::array<std::complex<double>, fftSize> fftBuf{};
    std::array<double, numBins> powerBins{};
    std::array<BandWeightRange, nodeCount> bandRanges{};
    CurveDb smoothedDb{};

    double sampleRate{48000.0};
    std::size_t ringWrite{};
    std::size_t samplesSinceHop{};
    std::size_t filledSamples{};
};
} // namespace spaceit::ui
