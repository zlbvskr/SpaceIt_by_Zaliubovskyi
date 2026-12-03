// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (c) 2026 Roman Zaliubovskyi

#pragma once
#include <array>
#include <chrono>

namespace spaceit::ui::panel_detail
{
using Clock = std::chrono::steady_clock;
struct KnobPosition
{
    const char *parameter;
    const char *label;
    const char *tooltip;
    int x, y, labelY, diameter, inputWidth, topOffset;
};

inline constexpr std::array<KnobPosition, 5> knobPositions{{
    {"space", "SPACE", "Scales dynamic sidechain cut depth (0-100%). Zero renders exact dry audio.", 640, 256,
     392, 180, 246, 123},
    {"rangeLowHz", "LOW CUT", "Sets lower detector key cutoff (20 Hz-20 kHz) and LISTEN KEY filter edge.", 179,
     374, 446, 84, 150, 69},
    {"rangeHighHz", "HIGH CUT", "Sets upper detector key cutoff (20 Hz-20 kHz) and LISTEN KEY filter edge.",
     346, 374, 446, 84, 150, 69},
    {"attackMs", "ATTACK", "Sets maximum cut rise slew rate (0.50-60.00 ms) per control tick.", 934, 374, 446,
     84, 150, 69},
    {"releaseMs", "RELEASE", "Sets exponential release time constant (20.00-600.00 ms) after 3 ms hold.", 1101,
     374, 446, 84, 150, 69},
}};
} // namespace spaceit::ui::panel_detail
