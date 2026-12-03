// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (c) 2026 Roman Zaliubovskyi

#include "FreezeControl.h"

#include <algorithm>

namespace spaceit::dsp
{
namespace
{
constexpr double freezeFadeSeconds = 0.020;
}

void FreezeControl::prepare(const Setup &setup) noexcept
{
    availableBands = setup.availableBands;
    transitionSamples = static_cast<std::size_t>(std::lround(setup.sampleRate * freezeFadeSeconds));
    trim(captured);
    reset();
}

void FreezeControl::reset() noexcept
{
    blending = false;
}

void FreezeControl::release() noexcept
{
    availableBands = bandCount;
    transitionSamples = 0;
    reset();
}

void FreezeControl::trim(FrozenShape &shape) const noexcept
{
    std::fill(shape.activity.begin() + static_cast<std::ptrdiff_t>(availableBands), shape.activity.end(), 0.0);
    if (!validFrozenShape(shape))
        shape = {};
}

FreezeStatus FreezeControl::status() const noexcept
{
    if (captured.geometryVersion != 0)
        return FreezeStatus::captured;
    return armed ? FreezeStatus::pending : FreezeStatus::live;
}

void FreezeControl::request(bool enabled, std::uint64_t position) noexcept
{
    if (enabled)
        armed = captured.geometryVersion == 0;
    else
    {
        armed = false;
        if (captured.geometryVersion != 0)
            retarget({}, position);
    }
}

void FreezeControl::restore(const FrozenShape &shape) noexcept
{
    auto usable = validFrozenShape(shape) ? shape : FrozenShape{};
    trim(usable);
    captured = usable;
    armed = false;
    blending = false;
}

double FreezeControl::fraction(std::uint64_t position) const noexcept
{
    if (!blending)
        return 1.0;
    const auto elapsed = position - transitionStart;
    return elapsed >= transitionSamples ? 1.0
                                        : static_cast<double>(elapsed) / static_cast<double>(transitionSamples);
}

void FreezeControl::retarget(const FrozenShape &next, std::uint64_t position) noexcept
{
    const auto u = fraction(position);
    const auto endLiveWeight = captured.geometryVersion == 0 ? 1.0 : 0.0;
    startLiveWeight = std::lerp(startLiveWeight, endLiveWeight, u);
    for (std::size_t i = 0; i < bandCount; ++i)
        startFrozen[i] = std::lerp(startFrozen[i], captured.activity[i], u);
    captured = next;
    transitionStart = position;
    blending = transitionSamples != 0;
}

const std::array<double, bandCount> &FreezeControl::atTick(const std::array<double, bandCount> &live,
                                                           std::uint64_t position) noexcept
{
    if (armed && std::ranges::any_of(live, [](double value) { return value >= minimumCaptureActivity; }))
    {
        const FrozenShape next{freezeGeometryVersion, live};
        retarget(next, position);
        armed = false;
    }
    const auto u = fraction(position);
    blending = u != 1.0;
    const auto hasCapture = captured.geometryVersion != 0;
    if (!blending)
        return hasCapture ? captured.activity : live;

    const auto liveWeight = std::lerp(startLiveWeight, hasCapture ? 0.0 : 1.0, u);
    for (std::size_t i = 0; i < availableBands; ++i)
    {
        const auto frozen = std::lerp(startFrozen[i], captured.activity[i], u);
        blended[i] = std::min(1.0, frozen + liveWeight * live[i]);
    }
    return blended;
}
} // namespace spaceit::dsp
