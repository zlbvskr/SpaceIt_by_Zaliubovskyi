// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (c) 2026 Roman Zaliubovskyi

#include "ResponsePlot.h"
#include "dsp/SvfBandpass.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace spaceit::ui
{
namespace
{
using Complex = std::complex<double>;

struct StereoTransfer
{
    Complex lane0{1.0};
    Complex lane1{1.0};
    Complex crossLane{};
};

StereoTransfer branchTransfer(const dsp::WetBranchFrame &branch, const Complex *responses, std::size_t bands,
                              bool mono, bool displayMidSide) noexcept
{
    StereoTransfer response;
    for (std::size_t i = 0; i < bands; ++i)
    {
        const auto leftMix = branch.appliedMix[0][i];
        const auto rightMix = branch.appliedMix[1][i];
        if (leftMix != 0.0)
            response.lane0 *= 1.0 + leftMix * responses[i];
        if (!mono && rightMix != 0.0)
            response.lane1 *= 1.0 + rightMix * responses[i];
    }

    if (!mono && branch.midSide != displayMidSide)
    {
        // Conjugate the diagonal transfer by the orthonormal L/R <-> M/S matrix.
        const auto center = 0.5 * (response.lane0 + response.lane1);
        const auto side = 0.5 * (response.lane0 - response.lane1);
        response = {center, center, side};
    }
    return response;
}

StereoTransfer blendBranches(StereoTransfer primary, const StereoTransfer &secondary, double blend) noexcept
{
    return {primary.lane0 + blend * (secondary.lane0 - primary.lane0),
            primary.lane1 + blend * (secondary.lane1 - primary.lane1),
            primary.crossLane + blend * (secondary.crossLane - primary.crossLane)};
}
} // namespace

void ResponsePlot::prepare(double newRate) noexcept
{
    sampleRate = newRate >= 8000.0 && newRate <= 384000.0 ? newRate : 48000.0;
    const auto upperFrequency = std::min(highFrequencyHz, sampleRate * 0.5);
    const auto upperCenter = std::min(highFrequencyHz, sampleRate * 0.46);
    const auto span = std::log(upperFrequency / lowFrequencyHz);
    std::array<double, dsp::bandCount> prewarpedCenters{};
    supportedBands = 0;
    for (std::size_t i = 0; i < bandCenters.size(); ++i)
    {
        const auto fraction = static_cast<double>(i) / static_cast<double>(bandCenters.size() - 1);
        const auto center = lowFrequencyHz * std::pow(highFrequencyHz / lowFrequencyHz, fraction);
        bandCenters[i] = center;
        if (center <= upperCenter)
        {
            prewarpedCenters[i] = std::tan(std::numbers::pi * center / sampleRate);
            ++supportedBands;
        }
    }

    for (std::size_t i = 0; i < plotFrequencies.size(); ++i)
    {
        const auto fraction = static_cast<double>(i) / static_cast<double>(plotFrequencies.size() - 1);
        const auto hz =
            i + 1 == plotFrequencies.size() ? upperFrequency : lowFrequencyHz * std::exp(span * fraction);
        plotFrequencies[i] = hz;
        auto &row = responses[i];
        row.fill({});
        if (hz >= sampleRate * 0.5)
            continue;
        const auto warped = std::tan(std::numbers::pi * hz / sampleRate);
        for (std::size_t j = 0; j < supportedBands; ++j)
        {
            // Multiply the normalized analog numerator and denominator by center^2
            // to avoid division by a small prewarped low-frequency center.
            const auto center = prewarpedCenters[j];
            const auto damping = dsp::SvfBandpass::k * warped * center;
            row[j] = Complex{0.0, damping} / Complex{center * center - warped * warped, damping};
        }
    }
}

ResponsePlot::Points ResponsePlot::evaluate(const dsp::AnalysisFrame &frame) const noexcept
{
    Points result{};
    const auto bands = std::min(frame.validBandCount, supportedBands);
    if (bands == 0 || frame.mainChannels == 0 || frame.normalWetWeight == 0.0)
        return result;

    const bool mono = frame.mainChannels == 1;
    for (std::size_t i = 0; i < result.size(); ++i)
    {
        const auto *bandResponses = responses[i].data();
        auto transfer = branchTransfer(frame.wetBranches[0], bandResponses, bands, mono, frame.displayMidSide);
        const auto blend = frame.secondaryWetWeight;
        if (blend != 0.0)
        {
            const auto secondary =
                branchTransfer(frame.wetBranches[1], bandResponses, bands, mono, frame.displayMidSide);
            transfer = blendBranches(transfer, secondary, blend);
        }

        const auto wet = frame.normalWetWeight;
        const auto lane0 = std::norm(1.0 + wet * (transfer.lane0 - 1.0));
        const auto lane1 = std::norm(1.0 + wet * (transfer.lane1 - 1.0));
        const auto energy = mono ? lane0 : std::min(lane0, lane1) + std::norm(wet * transfer.crossLane);
        // The graph's positive value is attenuation. Keep over-range values for its marker.
        if (energy < 1.0)
            result[i] = -10.0 * std::log10(std::max(energy, 1e-24));
    }
    return result;
}
} // namespace spaceit::ui
