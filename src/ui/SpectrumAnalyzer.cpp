// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (c) 2026 Roman Zaliubovskyi

#include "SpectrumAnalyzer.h"

#include "dsp/KeyRange.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace spaceit::ui
{
namespace
{
void bitReverseAndButterfly(std::array<std::complex<double>, SpectrumAnalyzer::fftSize> &buf) noexcept
{
    constexpr std::size_t n = SpectrumAnalyzer::fftSize;
    std::size_t j = 0;
    for (std::size_t i = 1; i < n; ++i)
    {
        std::size_t bit = n >> 1;
        for (; j & bit; bit >>= 1)
            j ^= bit;
        j ^= bit;
        if (i < j)
            std::swap(buf[i], buf[j]);
    }

    for (std::size_t len = 2; len <= n; len <<= 1)
    {
        const double angle = -2.0 * std::numbers::pi / static_cast<double>(len);
        const std::complex<double> wLen{std::cos(angle), std::sin(angle)};
        const std::size_t half = len >> 1;
        for (std::size_t start = 0; start < n; start += len)
        {
            std::complex<double> w{1.0, 0.0};
            for (std::size_t k = 0; k < half; ++k)
            {
                const auto u = buf[start + k];
                const auto t = w * buf[start + k + half];
                buf[start + k] = u + t;
                buf[start + k + half] = u - t;
                w *= wLen;
            }
        }
    }
}

double tukeyOctaveWeight(double octOffset) noexcept
{
    constexpr double flatHalf = 1.0 / 24.0;
    constexpr double outerHalf = 1.0 / 12.0;
    const double d = std::abs(octOffset);
    if (d <= flatHalf)
        return 1.0;
    if (d >= outerHalf)
        return 0.0;
    return 0.5 * (1.0 + std::cos(std::numbers::pi * (d - flatHalf) / (outerHalf - flatHalf)));
}

struct PchipEndpoint
{
    double firstStep;
    double secondStep;
    double firstChord;
    double secondChord;
};

double endpointSlope(PchipEndpoint endpoint) noexcept
{
    const auto [h0, h1, d0, d1] = endpoint;
    if (d0 == 0.0)
        return 0.0;
    const double slope = ((2.0 * h0 + h1) * d0 - h0 * d1) / std::max(h0 + h1, 1e-12);
    if (slope * d0 <= 0.0)
        return 0.0;
    if (d0 * d1 <= 0.0 && std::abs(slope) > 3.0 * std::abs(d0))
        return 3.0 * d0;
    return slope;
}
} // namespace

const SpectrumAnalyzer::StaticTables &SpectrumAnalyzer::staticTables() noexcept
{
    static const StaticTables tables = [] {
        StaticTables t;
        double sumW2 = 0.0;
        for (std::size_t i = 0; i < fftSize; ++i)
        {
            const double w = 0.5 * (1.0 - std::cos(2.0 * std::numbers::pi * static_cast<double>(i) /
                                                   static_cast<double>(fftSize)));
            t.window[i] = w;
            sumW2 += w * w;
        }
        // Normalized single-sided Parseval divisor so a real full-scale sine A*sin(w*t) sums its main-lobe bin
        // powers to A^2.
        t.powerNormDivisor = 0.25 * static_cast<double>(fftSize) * sumW2;
        const double loMul = std::pow(2.0, -1.0 / 12.0);
        const double hiMul = std::pow(2.0, 1.0 / 12.0);
        for (std::size_t i = 0; i < nodeCount; ++i)
        {
            const double fc =
                frequencyForNormalizedX(static_cast<double>(i) / static_cast<double>(nodeCount - 1));
            t.frequencies[i] = fc;
            t.bandLo[i] = fc * loMul;
            t.bandHi[i] = fc * hiMul;
        }
        return t;
    }();
    return tables;
}

SpectrumAnalyzer::SpectrumAnalyzer() noexcept
{
    (void)staticTables();
    prepare(48000.0);
}

void SpectrumAnalyzer::prepare(double rateHz) noexcept
{
    sampleRate = std::isfinite(rateHz) && rateHz >= 8000.0 && rateHz <= 384000.0 ? rateHz : 48000.0;
    rebuildWeights();
    reset();
}

void SpectrumAnalyzer::reset() noexcept
{
    ringL.fill(0.0);
    ringR.fill(0.0);
    powerBins.fill(0.0);
    smoothedDb.fill(floorDb);
    ringWrite = 0;
    samplesSinceHop = 0;
    filledSamples = 0;
}

void SpectrumAnalyzer::rebuildWeights() noexcept
{
    const auto &tables = staticTables();
    const double binHz = sampleRate / static_cast<double>(fftSize);
    for (std::size_t i = 0; i < nodeCount; ++i)
    {
        const double fLo = tables.bandLo[i];
        const double fHi = tables.bandHi[i];
        const auto start =
            std::clamp(static_cast<std::size_t>(std::floor(fLo / binHz)), std::size_t{1}, numBins - 1);
        const auto end = std::clamp(static_cast<std::size_t>(std::ceil(fHi / binHz)), start, numBins - 1);
        bandRanges[i] = {start, end};
    }
}

std::size_t SpectrumAnalyzer::pushSamples(Lanes input, std::size_t count, bool stereoInput) noexcept
{
    if (count == 0)
        return 0;

    std::size_t hopsRun = 0;
    for (std::size_t i = 0; i < count; ++i)
    {
        const float rawL = input.left != nullptr ? input.left[i] : 0.0f;
        const float rawR = (stereoInput && input.right != nullptr) ? input.right[i] : rawL;
        ringL[ringWrite] = std::isfinite(rawL) ? static_cast<double>(rawL) : 0.0;
        ringR[ringWrite] = std::isfinite(rawR) ? static_cast<double>(rawR) : 0.0;
        ringWrite = (ringWrite + 1) & (fftSize - 1);
        if (filledSamples < fftSize)
            ++filledSamples;
        ++samplesSinceHop;
        if (samplesSinceHop >= hopSize)
        {
            samplesSinceHop -= hopSize;
            if (filledSamples >= fftSize)
            {
                runFft();
                ++hopsRun;
            }
        }
    }
    return hopsRun;
}

void SpectrumAnalyzer::runFft() noexcept
{
    const auto &tables = staticTables();
    // Pack both real stereo lanes into one 4096-point complex FFT.
    for (std::size_t n = 0; n < fftSize; ++n)
    {
        const std::size_t idx = (ringWrite + n) & (fftSize - 1);
        const double w = tables.window[n];
        fftBuf[n] = {ringL[idx] * w, ringR[idx] * w};
    }

    bitReverseAndButterfly(fftBuf);
    calculateBinPower(tables);
    updateCurve(tables);
}

void SpectrumAnalyzer::calculateBinPower(const StaticTables &tables) noexcept
{
    powerBins[0] = 0.0;
    const double invDiv = 1.0 / tables.powerNormDivisor;
    const double invHalfDiv = 0.5 * invDiv;
    for (std::size_t k = 1; k < numBins - 1; ++k)
    {
        const auto pos = fftBuf[k];
        const auto neg = fftBuf[fftSize - k];
        // Conjugate symmetry gives |L(k)|² + |R(k)|² = 0.5 * (|Z(k)|² + |Z(N-k)|²).
        const double p2 = std::norm(pos) + std::norm(neg);
        powerBins[k] = 0.5 * p2 * invHalfDiv;
    }
    powerBins[numBins - 1] = std::norm(fftBuf[numBins - 1]) * invDiv;
}

double SpectrumAnalyzer::wideBandPower(const BandPower &band, BandWeightRange range) const noexcept
{
    double sum = 0.0;
    for (std::size_t k = range.startBin; k <= range.endBin; ++k)
    {
        const double fk = static_cast<double>(k) * band.binHz;
        const double weight = tukeyOctaveWeight(std::log2(fk / band.centerHz));
        if (weight > 0.0)
            sum += weight * powerBins[k];
    }
    return sum;
}

double SpectrumAnalyzer::narrowBandPower(const BandPower &band) const noexcept
{
    const double exactBin = band.centerHz / band.binHz;
    const auto k0 = std::clamp(static_cast<std::size_t>(std::floor(exactBin)), std::size_t{1}, numBins - 2);
    const double frac = std::clamp(exactBin - static_cast<double>(k0), 0.0, 1.0);
    const auto windowSum = [&](std::size_t centerBin) noexcept {
        const auto lo = centerBin > 1 ? centerBin - 1 : std::size_t{1};
        const auto hi = std::min(numBins - 1, centerBin + 1);
        double sum = 0.0;
        for (std::size_t k = lo; k <= hi; ++k)
            sum += powerBins[k];
        return sum;
    };
    const double peakSum = (1.0 - frac) * windowSum(k0) + frac * windowSum(k0 + 1);
    const double avgNeighbor = 0.5 * (powerBins[std::max<std::size_t>(1, k0 > 2 ? k0 - 2 : 1)] +
                                      powerBins[std::min(numBins - 1, k0 + 3)]);
    const double localPeak = (1.0 - frac) * powerBins[k0] + frac * powerBins[k0 + 1];
    const double ratio = localPeak / std::max(avgNeighbor, 1e-18);
    const double tonalAlpha = std::clamp((ratio - 2.0) / 3.0, 0.0, 1.0);
    const double baseScale = std::clamp(band.bandwidthHz / (1.8 * band.binHz), 0.05, 1.0);
    const double weight = baseScale + tonalAlpha * (1.0 - baseScale);
    return peakSum * weight;
}

void SpectrumAnalyzer::updateCurve(const StaticTables &tables) noexcept
{
    const double binHz = sampleRate / static_cast<double>(fftSize);
    const double wideMinHz = binHz * 14.0;
    const double wideFullHz = binHz * 26.0;
    for (std::size_t i = 0; i < nodeCount; ++i)
    {
        const double fc = tables.frequencies[i];
        if (fc >= sampleRate * 0.495)
        {
            smoothedDb[i] = floorDb;
            continue;
        }

        // Blend the 1/6-octave Tukey window into fractional-bin interpolation at low frequencies.
        const BandPower band{
            .centerHz = fc, .bandwidthHz = tables.bandHi[i] - tables.bandLo[i], .binHz = binHz};
        const double sumWide = fc >= wideMinHz ? wideBandPower(band, bandRanges[i]) : 0.0;
        const double sumNarrow = fc <= wideFullHz ? narrowBandPower(band) : 0.0;
        const double wideAlpha = std::clamp((fc - wideMinHz) / std::max(1.0, wideFullHz - wideMinHz), 0.0, 1.0);
        const double sumP =
            fc <= wideMinHz
                ? sumNarrow
                : (fc >= wideFullHz ? sumWide : ((1.0 - wideAlpha) * sumNarrow + wideAlpha * sumWide));

        const double db = 10.0 * std::log10(std::max(sumP, 1e-12));
        smoothedDb[i] = std::clamp(std::isfinite(db) ? db : floorDb, floorDb, ceilDb);
    }
}

double SpectrumAnalyzer::frequencyForNormalizedX(double normX) noexcept
{
    const double t = std::clamp(normX, 0.0, 1.0);
    return minHz * std::pow(maxHz / minHz, t);
}

double SpectrumAnalyzer::normalizedXForFrequency(double hz) noexcept
{
    if (!std::isfinite(hz) || hz <= minHz)
        return 0.0;
    if (hz >= maxHz)
        return 1.0;
    return std::log(hz / minHz) / std::log(maxHz / minHz);
}

double SpectrumAnalyzer::normalizedYForDb(double db) noexcept
{
    if (!std::isfinite(db))
        return 1.0;
    return std::clamp((ceilDb - db) / (ceilDb - floorDb), 0.0, 1.0);
}

double SpectrumAnalyzer::detectionSlopeDb(const SlopeQuery &query) noexcept
{
    const auto rate = query.sampleRate;
    const auto frequencyHz = query.frequencyHz;
    if (!std::isfinite(rate) || rate < 8000.0 || !std::isfinite(frequencyHz) || frequencyHz <= 0.0)
        return 0.0;
    if (frequencyHz >= rate * 0.5)
        return floorDb;

    const auto range = dsp::projectRange({.low = query.low.cutoffHz, .high = query.high.cutoffHz});
    const double effectiveLow = std::clamp(std::exp2(range.low), 20.0, std::min(20000.0, 0.46 * rate));
    const double effectiveHigh = std::clamp(std::exp2(range.high), 20.0, std::min(20000.0, 0.46 * rate));

    const double wf = std::tan(std::numbers::pi * frequencyHz / rate);
    double totalDb = 0.0;

    if (!range.openLow)
    {
        const double wc = std::tan(std::numbers::pi * effectiveLow / rate);
        const int order = std::clamp(query.low.slopeDbOct, 12, 48) / 6;
        const double ratio = wc / std::max(wf, 1e-15);
        totalDb += -10.0 / std::log(10.0) * std::log1p(std::pow(ratio, 2 * order));
    }
    if (!range.openHigh)
    {
        const double wc = std::tan(std::numbers::pi * effectiveHigh / rate);
        const int order = std::clamp(query.high.slopeDbOct, 12, 48) / 6;
        const double ratio = wf / std::max(wc, 1e-15);
        totalDb += -10.0 / std::log(10.0) * std::log1p(std::pow(ratio, 2 * order));
    }
    return totalDb;
}

void SpectrumAnalyzer::computePchipSlopes(PchipNodes nodes, std::span<double> slopesOut) noexcept
{
    const auto count = slopesOut.size();
    const auto [xs, ys] = nodes;
    if (count == 0 || xs.size() != count || ys.size() != count)
        return;
    if (count == 1)
    {
        slopesOut[0] = 0.0;
        return;
    }

    auto chord = [&](std::size_t i) noexcept {
        const double dx = std::max(xs[i + 1] - xs[i], 1e-12);
        return (ys[i + 1] - ys[i]) / dx;
    };

    if (count == 2)
    {
        const double d = chord(0);
        slopesOut[0] = d;
        slopesOut[1] = d;
        return;
    }

    for (std::size_t i = 1; i + 1 < count; ++i)
    {
        const double d0 = chord(i - 1);
        const double d1 = chord(i);
        if (d0 * d1 <= 0.0)
        {
            slopesOut[i] = 0.0;
            continue;
        }
        const double h0 = std::max(xs[i] - xs[i - 1], 1e-12);
        const double h1 = std::max(xs[i + 1] - xs[i], 1e-12);
        const double w1 = 2.0 * h1 + h0;
        const double w2 = h1 + 2.0 * h0;
        slopesOut[i] = (w1 + w2) / (w1 / d0 + w2 / d1);
    }

    slopesOut[0] = endpointSlope({.firstStep = xs[1] - xs[0],
                                  .secondStep = xs[2] - xs[1],
                                  .firstChord = chord(0),
                                  .secondChord = chord(1)});
    slopesOut[count - 1] = endpointSlope({.firstStep = xs[count - 1] - xs[count - 2],
                                          .secondStep = xs[count - 2] - xs[count - 3],
                                          .firstChord = chord(count - 2),
                                          .secondChord = chord(count - 3)});
}
} // namespace spaceit::ui
