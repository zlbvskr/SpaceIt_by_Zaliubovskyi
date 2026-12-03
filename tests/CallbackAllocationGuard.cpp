// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (c) 2026 Roman Zaliubovskyi

#include "CallbackAllocationGuard.h"

#include <cstdlib>
#include <limits>
#include <new>

#ifdef _WIN32
#include <malloc.h>
#endif

namespace
{
thread_local spaceit::test::AllocationCounts *activeGuard = nullptr;

void noteAllocation() noexcept
{
    if (activeGuard != nullptr)
        ++activeGuard->allocations;
}

void noteFree(void *memory) noexcept
{
    if (activeGuard != nullptr && memory != nullptr)
        ++activeGuard->frees;
}

void *allocate(std::size_t size)
{
    noteAllocation();
    if (auto *memory = std::malloc(size == 0 ? 1 : size))
        return memory;
    throw std::bad_alloc{};
}

void *allocateAligned(std::size_t size, std::align_val_t alignment)
{
    noteAllocation();
    const auto align = static_cast<std::size_t>(alignment);
    size = size == 0 ? 1 : size;
#ifdef _WIN32
    auto *memory = _aligned_malloc(size, align);
#else
    if (size > std::numeric_limits<std::size_t>::max() - (align - 1))
        throw std::bad_alloc{};
    auto *memory = std::aligned_alloc(align, (size + align - 1) & ~(align - 1));
#endif
    if (memory != nullptr)
        return memory;
    throw std::bad_alloc{};
}

void deallocate(void *memory) noexcept
{
    noteFree(memory);
    std::free(memory);
}

void deallocateAligned(void *memory) noexcept
{
    noteFree(memory);
#ifdef _WIN32
    _aligned_free(memory);
#else
    std::free(memory);
#endif
}
} // namespace

void *operator new(std::size_t size)
{
    return allocate(size);
}
void *operator new[](std::size_t size)
{
    return allocate(size);
}
void *operator new(std::size_t size, std::align_val_t align)
{
    return allocateAligned(size, align);
}
void *operator new[](std::size_t size, std::align_val_t align)
{
    return allocateAligned(size, align);
}

void *operator new(std::size_t size, const std::nothrow_t &) noexcept
{
    try
    {
        return allocate(size);
    }
    catch (const std::bad_alloc &)
    {
        return nullptr;
    }
}

void *operator new[](std::size_t size, const std::nothrow_t &) noexcept
{
    return ::operator new(size, std::nothrow);
}

void *operator new(std::size_t size, std::align_val_t align, const std::nothrow_t &) noexcept
{
    try
    {
        return allocateAligned(size, align);
    }
    catch (const std::bad_alloc &)
    {
        return nullptr;
    }
}

void *operator new[](std::size_t size, std::align_val_t align, const std::nothrow_t &) noexcept
{
    return ::operator new(size, align, std::nothrow);
}

void operator delete(void *memory) noexcept
{
    deallocate(memory);
}
void operator delete[](void *memory) noexcept
{
    deallocate(memory);
}
void operator delete(void *memory, std::size_t) noexcept
{
    deallocate(memory);
}
void operator delete[](void *memory, std::size_t) noexcept
{
    deallocate(memory);
}
void operator delete(void *memory, const std::nothrow_t &) noexcept
{
    deallocate(memory);
}
void operator delete[](void *memory, const std::nothrow_t &) noexcept
{
    deallocate(memory);
}

void operator delete(void *memory, std::align_val_t) noexcept
{
    deallocateAligned(memory);
}
void operator delete[](void *memory, std::align_val_t) noexcept
{
    deallocateAligned(memory);
}
void operator delete(void *memory, std::size_t, std::align_val_t) noexcept
{
    deallocateAligned(memory);
}
void operator delete[](void *memory, std::size_t, std::align_val_t) noexcept
{
    deallocateAligned(memory);
}
void operator delete(void *memory, std::align_val_t, const std::nothrow_t &) noexcept
{
    deallocateAligned(memory);
}
void operator delete[](void *memory, std::align_val_t, const std::nothrow_t &) noexcept
{
    deallocateAligned(memory);
}

namespace spaceit::test
{
CallbackAllocationGuard::CallbackAllocationGuard() noexcept : previous(activeGuard)
{
    activeGuard = &recorded;
}

CallbackAllocationGuard::~CallbackAllocationGuard()
{
    activeGuard = previous;
}

bool allocationGuardPositiveControl()
{
    CallbackAllocationGuard guard;
    const auto size = std::size_t{32};
    const auto align = std::align_val_t{64};
    auto *const scalar = ::operator new(size);
    auto *const array = ::operator new[](size);
    auto *const aligned = ::operator new(size, align);
    auto *const alignedArray = ::operator new[](size, align, std::nothrow);
    const auto positiveAlignment = alignedArray != nullptr;
    ::operator delete(scalar, size);
    ::operator delete[](array);
    ::operator delete(aligned, size, align);
    ::operator delete[](alignedArray, align, std::nothrow);
    const auto counts = guard.counts();
    return positiveAlignment && counts.allocations == 4 && counts.frees == 4;
}
} // namespace spaceit::test
