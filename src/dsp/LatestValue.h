// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (c) 2026 Roman Zaliubovskyi

#pragma once

#include <array>
#include <atomic>
#include <type_traits>

namespace spaceit::dsp
{
// Each side has one slot it owns. An exchange transfers that slot to the middle
// and gives the caller exclusive ownership of the old middle slot.
// Calls on each side must come from one thread or be serialized by the caller.
template <class T> class LatestValue
{
    static_assert(std::is_trivially_copyable_v<T> && std::is_trivially_copy_assignable_v<T>);
    static_assert(std::atomic<unsigned>::is_always_lock_free);

  public:
    void publish(const T &value) noexcept
    {
        slots[writeSlot] = value;
        writeSlot = middle.exchange(writeSlot | dirty, std::memory_order_acq_rel) & slotMask;
    }

    [[nodiscard]] bool tryRead(T &value) noexcept
    {
        if ((middle.load(std::memory_order_acquire) & dirty) == 0)
            return false;

        readSlot = middle.exchange(readSlot, std::memory_order_acq_rel) & slotMask;
        value = slots[readSlot];
        return true;
    }

  private:
    static constexpr unsigned dirty = 1u << 2;
    static constexpr unsigned slotMask = dirty - 1u;
    std::array<T, 3> slots{};
    std::atomic<unsigned> middle{1};
    unsigned writeSlot = 2;
    unsigned readSlot = 0;
};
} // namespace spaceit::dsp
