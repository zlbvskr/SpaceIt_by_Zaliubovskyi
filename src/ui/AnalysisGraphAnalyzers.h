// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (c) 2026 Roman Zaliubovskyi

#pragma once

#include "AnalysisGraph.h"

namespace spaceit::ui
{
struct AnalysisGraph::Analyzers
{
    SpectrumAnalyzer primary;
    SpectrumAnalyzer secondary;
    SpectrumAnalyzer::CurveDb primarySmooth{};
    SpectrumAnalyzer::CurveDb secondarySmooth{};

    Analyzers() noexcept
    {
        primarySmooth.fill(SpectrumAnalyzer::floorDb);
        secondarySmooth.fill(SpectrumAnalyzer::floorDb);
    }

    void prepare(double sr) noexcept
    {
        primary.prepare(sr);
        secondary.prepare(sr);
        primarySmooth.fill(SpectrumAnalyzer::floorDb);
        secondarySmooth.fill(SpectrumAnalyzer::floorDb);
    }

    void reset() noexcept
    {
        primary.reset();
        secondary.reset();
        primarySmooth.fill(SpectrumAnalyzer::floorDb);
        secondarySmooth.fill(SpectrumAnalyzer::floorDb);
    }
};
} // namespace spaceit::ui
