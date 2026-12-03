// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (c) 2026 Roman Zaliubovskyi

#pragma once

#include <cstddef>

namespace spaceit::test
{
struct AllocationCounts
{
    std::size_t allocations{};
    std::size_t frees{};
};

class CallbackAllocationGuard
{
  public:
    CallbackAllocationGuard() noexcept;
    ~CallbackAllocationGuard();
    CallbackAllocationGuard(const CallbackAllocationGuard &) = delete;
    CallbackAllocationGuard &operator=(const CallbackAllocationGuard &) = delete;

    [[nodiscard]] AllocationCounts counts() const noexcept { return recorded; }

  private:
    AllocationCounts recorded;
    AllocationCounts *previous;
};

// Explicit calls avoid permissible allocation elision on new-expressions.
[[nodiscard]] bool allocationGuardPositiveControl();
} // namespace spaceit::test
