// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (c) 2026 Roman Zaliubovskyi

#pragma once

#include "SessionTypes.h"

#include <cstddef>
#include <optional>
#include <span>
#include <vector>

namespace spaceit::dsp
{
struct SessionState
{
    ParameterSnapshot parameters{};
    FrozenShape frozen{};
};

// State encoding and validation run outside the audio callback.
[[nodiscard]] std::vector<std::byte> encodeSessionState(const SessionState &state);
[[nodiscard]] std::optional<SessionState> decodeSessionState(std::span<const std::byte> bytes) noexcept;
} // namespace spaceit::dsp
