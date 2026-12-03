// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (c) 2026 Roman Zaliubovskyi

#pragma once

#include "SessionTypes.h"

#include <array>
#include <cstddef>
#include <cstdint>

namespace spaceit::dsp
{
inline constexpr double detectorFloorDb = -120.0;

enum class KeyStatus : std::uint8_t
{
    disabled,
    waiting,
    active
};

struct WetBranchFrame
{
    bool midSide{};
    std::array<std::array<double, bandCount>, 2> appliedMix{};
};

struct AnalysisFrame
{
    // Index of the sample included in the latest control tick.
    std::uint64_t samplePosition{};
    std::size_t validBandCount{};
    std::size_t mainChannels{};
    bool displayMidSide{};
    KeyStatus keyStatus = KeyStatus::disabled;
    std::array<double, bandCount> levelDb = [] {
        std::array<double, bandCount> levels{};
        levels.fill(detectorFloorDb);
        return levels;
    }();
    std::array<double, bandCount> rangeWeight{};
    // Smooth knee activity after range weighting, independent of SPACE and Max Cut.
    std::array<double, bandCount> activity{};
    std::array<double, bandCount> requestedCutDb{};
    std::array<double, bandCount> slewedCutDb{};
    // Linear mix applied on samplePosition, including the first step of its ramp.
    // Centered L/R compatibility view for the calibration and scalar fixtures.
    std::array<double, bandCount> appliedMix{};
    std::array<WetBranchFrame, 2> wetBranches{};
    double secondaryWetWeight{};
    // Gain of the normal wet-vs-dry response, independent of audition.
    double normalWetWeight = 1.0;
    double listenWeight{};
    double deltaWeight{};
    FreezeStatus freezeStatus = FreezeStatus::live;
    MonitorMode monitorMode = MonitorMode::normal;
    std::uint32_t stateRecoveries{};
    std::uint32_t cutStateRecoveries{};
};
} // namespace spaceit::dsp
