// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (c) 2026 Roman Zaliubovskyi

#pragma once

#include "AnalysisFrame.h"

namespace spaceit::dsp
{
enum class OverlapMode : std::uint8_t
{
    raw,
    fixed
};
inline constexpr OverlapMode defaultOverlapMode = OverlapMode::fixed;

class OverlapFit
{
  public:
    void prepare(double sampleRate, const std::array<double, bandCount> &centers,
                 std::size_t validBands) noexcept;
    [[nodiscard]] std::array<double, bandCount> apply(const std::array<double, bandCount> &desired,
                                                      double ceiling) const noexcept;

  private:
    static constexpr std::size_t radius = 3;
    std::array<std::array<double, 2 * radius + 1>, bandCount> influence{};
    std::size_t count{};
};
} // namespace spaceit::dsp
