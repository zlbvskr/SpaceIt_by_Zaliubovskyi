// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (c) 2026 Roman Zaliubovskyi

#pragma once
#include <atomic>
#include <cstdint>

namespace spaceit::plugin::processor_detail
{
// Each request has a serial so the audio owner cannot acknowledge a superseded UI action.
inline constexpr std::uint64_t commandMask = 3;
template <typename Mode> constexpr Mode commandValue(std::uint64_t command) noexcept
{
    return static_cast<Mode>(command & commandMask);
}

template <typename Mode> constexpr std::uint64_t withCommandValue(std::uint64_t command, Mode mode) noexcept
{
    return (command & ~commandMask) | static_cast<std::uint64_t>(mode);
}

template <typename Mode> void issueCommand(std::atomic<std::uint64_t> &request, Mode mode) noexcept
{
    request.store(withCommandValue(request.load() + commandMask + 1, mode));
}

template <typename Mode>
void acknowledgeCommand(std::atomic<std::uint64_t> &request, std::uint64_t &applied, Mode mode) noexcept
{
    const auto updated = withCommandValue(applied, mode);
    auto expected = applied;
    if (updated != applied && request.compare_exchange_strong(expected, updated))
        applied = updated;
}
} // namespace spaceit::plugin::processor_detail
