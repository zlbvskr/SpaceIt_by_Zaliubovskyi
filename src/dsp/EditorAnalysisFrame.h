// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (c) 2026 Roman Zaliubovskyi

#pragma once

#include "AnalysisFrame.h"

namespace spaceit::dsp
{
struct EditorAnalysisFrame
{
    AnalysisFrame analysis;
    std::array<double, bandCount> mainLevelDb = [] {
        std::array<double, bandCount> levels{};
        levels.fill(detectorFloorDb);
        return levels;
    }();
    double sampleRate{};
    bool mainAvailable{};
    bool selfKey{};
};
} // namespace spaceit::dsp
