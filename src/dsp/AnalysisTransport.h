// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (c) 2026 Roman Zaliubovskyi

#pragma once

#include "EditorAnalysisFrame.h"

#include <atomic>

namespace spaceit::dsp
{
class AnalysisTransport
{
  public:
    struct Request
    {
        std::uint64_t generation{};
        bool includeMain{};
    };

    static constexpr std::size_t capacity = 8;

    // open, close and readLatest belong to the message-thread consumer.
    std::uint64_t open(bool includeMain) noexcept
    {
        requested.store(0, std::memory_order_release);
        // The consumer can free all published slots. An in-flight producer may
        // still publish an old-generation frame, which readLatest discards.
        const auto published = publishedIndex.load(std::memory_order_acquire);
        consumedIndex.store(published, std::memory_order_release);
        if (++lastGeneration > generationMask)
            lastGeneration = 1;
        requested.store((lastGeneration << 1) | static_cast<std::uint64_t>(includeMain),
                        std::memory_order_release);
        return lastGeneration;
    }

    void close(std::uint64_t generation) noexcept
    {
        if (currentRequest().generation == generation)
            requested.store(0, std::memory_order_release);
    }

    [[nodiscard]] bool readLatest(std::uint64_t generation, EditorAnalysisFrame &frame) noexcept
    {
        if (generation == 0 || currentRequest().generation != generation)
            return false;

        const auto published = publishedIndex.load(std::memory_order_acquire);
        const auto consumed = consumedIndex.load(std::memory_order_relaxed);
        const Slot *newest = nullptr;
        for (auto index = consumed; index != published; ++index)
        {
            const auto &slot = slots[index % capacity];
            if (slot.generation == generation)
                newest = &slot;
        }
        if (newest != nullptr)
            frame = newest->frame;
        // Release only after the final slot copy so the producer cannot
        // overwrite any payload still owned by the consumer.
        consumedIndex.store(published, std::memory_order_release);
        return newest != nullptr;
    }

    // The audio owner reads the request and is the sole caller of publish.
    [[nodiscard]] Request currentRequest() const noexcept
    {
        const auto command = requested.load(std::memory_order_acquire);
        return {command >> 1, (command & 1) != 0};
    }

    [[nodiscard]] bool publish(std::uint64_t generation, const EditorAnalysisFrame &frame) noexcept
    {
        if (generation == 0 || currentRequest().generation != generation)
            return false;
        const auto published = publishedIndex.load(std::memory_order_relaxed);
        const auto consumed = consumedIndex.load(std::memory_order_acquire);
        if (published - consumed >= capacity)
            return false;

        slots[published % capacity] = {generation, frame};
        publishedIndex.store(published + 1, std::memory_order_release);
        return true;
    }

  private:
    static_assert(std::atomic<std::uint64_t>::is_always_lock_free);
    static constexpr std::uint64_t generationMask = (std::uint64_t{1} << 63) - 1;

    struct Slot
    {
        std::uint64_t generation{};
        EditorAnalysisFrame frame;
    };

    std::array<Slot, capacity> slots{};
    alignas(64) std::atomic<std::uint64_t> publishedIndex{0};
    alignas(64) std::atomic<std::uint64_t> consumedIndex{0};
    alignas(64) std::atomic<std::uint64_t> requested{0};
    std::uint64_t lastGeneration{};
};
} // namespace spaceit::dsp
