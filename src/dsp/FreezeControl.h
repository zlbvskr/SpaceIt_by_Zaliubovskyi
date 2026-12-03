// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (c) 2026 Roman Zaliubovskyi

#pragma once

#include "SessionTypes.h"

namespace spaceit::dsp
{
class FreezeControl
{
  public:
    struct Setup
    {
        double sampleRate;
        std::size_t availableBands;
    };

    void prepare(const Setup &) noexcept;
    void reset() noexcept;
    void release() noexcept;
    void request(bool enabled, std::uint64_t position) noexcept;
    void restore(const FrozenShape &) noexcept;
    [[nodiscard]] const std::array<double, bandCount> &atTick(const std::array<double, bandCount> &live,
                                                              std::uint64_t position) noexcept;
    const std::array<double, bandCount> &atTick(const std::array<double, bandCount> &&, std::uint64_t) = delete;
    [[nodiscard]] const FrozenShape &shape() const noexcept { return captured; }
    [[nodiscard]] FreezeStatus status() const noexcept;

  private:
    [[nodiscard]] double fraction(std::uint64_t position) const noexcept;
    void retarget(const FrozenShape &, std::uint64_t position) noexcept;
    void trim(FrozenShape &) const noexcept;

    FrozenShape captured;
    std::array<double, bandCount> startFrozen{};
    std::array<double, bandCount> blended{};
    double startLiveWeight = 1.0;
    std::uint64_t transitionStart{};
    std::size_t transitionSamples{};
    std::size_t availableBands = bandCount;
    bool blending{};
    bool armed{};
};
} // namespace spaceit::dsp
