// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (c) 2026 Roman Zaliubovskyi

#pragma once

#include "ui/MonitorSampleFrame.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>

namespace spaceit::plugin
{
using ui::MonitorSampleFrame;
using ui::MonitorStreamFormat;
using ui::MonitorStreamInfo;

// Lock-free SPSC sample-aligned ring capturing pre-cut key, pre-cut dry main,
// and post-process wet/delta main without modifying DSP buffers or core code.
class MonitorStreamTap
{
  public:
    static constexpr std::size_t capacity = 16384; // Power of 2: ~341 ms @ 48 kHz
    static constexpr std::size_t mask = capacity - 1;

    static constexpr std::uint8_t flagHostBypassed = MonitorSampleFrame::flagHostBypassed;
    static constexpr std::uint8_t flagInternalBypass = MonitorSampleFrame::flagInternalBypass;
    static constexpr std::uint8_t flagAuditionHold = MonitorSampleFrame::flagAuditionHold;
    static constexpr std::uint8_t flagDeltaActive = MonitorSampleFrame::flagDeltaActive;
    static constexpr std::uint8_t flagKeyPresent = MonitorSampleFrame::flagKeyPresent;
    static constexpr std::uint8_t flagKeyStereo = MonitorSampleFrame::flagKeyStereo;

    void configure(MonitorStreamFormat format) noexcept
    {
        stream.fetch_add(1, std::memory_order_release);
        rate.store(format.sampleRate > 0.0 ? format.sampleRate : 48000.0, std::memory_order_relaxed);
        channels.store(format.mainChannels, std::memory_order_relaxed);
        writePending = 0;
        const auto pos = published.load(std::memory_order_relaxed);
        consumed.store(pos, std::memory_order_release);
        stream.fetch_add(1, std::memory_order_release);
    }

    void reset() noexcept
    {
        stream.fetch_add(1, std::memory_order_release);
        writePending = 0;
        const auto pos = published.load(std::memory_order_relaxed);
        consumed.store(pos, std::memory_order_release);
        stream.fetch_add(1, std::memory_order_release);
    }

    [[nodiscard]] std::uint64_t open() noexcept
    {
        requested.store(0, std::memory_order_release);
        consumed.store(published.load(std::memory_order_acquire), std::memory_order_release);
        if (++lastGeneration == 0)
            ++lastGeneration;
        requested.store(lastGeneration, std::memory_order_release);
        return lastGeneration;
    }

    void close(std::uint64_t generation) noexcept
    {
        if (currentGeneration() == generation)
            requested.store(0, std::memory_order_release);
    }

    [[nodiscard]] std::uint64_t currentGeneration() const noexcept
    {
        return requested.load(std::memory_order_acquire);
    }

    template <typename Sample> struct InputBlock
    {
        std::span<const Sample *const> dry;
        std::span<const Sample *const> key;
        std::size_t sampleCount;
    };

    struct CommitInfo
    {
        std::size_t sourceOffset;
        std::uint8_t flags;
    };

    // Copy inputs before DSP overwrites any aliased output buffers.
    template <typename Sample>
    std::size_t writePreProcess(std::uint64_t generation, const InputBlock<Sample> &block) noexcept
    {
        writePending = 0;
        const auto &[dry, key, sampleCount] = block;
        if (generation == 0 || currentGeneration() != generation || sampleCount == 0 || dry.empty() ||
            dry.size() > 2)
            return 0;

        const auto pub = published.load(std::memory_order_relaxed);
        const auto con = consumed.load(std::memory_order_acquire);
        const auto freeSlots = capacity - static_cast<std::size_t>(pub - con);
        if (freeSlots == 0)
            return 0;

        // If a single block exceeds ring free space, record the trailing window cleanly.
        const auto toCopy = std::min(sampleCount, freeSlots);
        const auto srcOffset = sampleCount - toCopy;
        for (std::size_t i = 0; i < toCopy; ++i)
        {
            auto &slot = (*frames)[(pub + i) & mask];
            const auto si = srcOffset + i;
            const float d0 = dry[0] ? static_cast<float>(dry[0][si]) : 0.0f;
            const float d1 = (dry.size() == 2 && dry[1]) ? static_cast<float>(dry[1][si]) : d0;
            slot.dryLeft = d0;
            slot.dryRight = d1;

            if (!key.empty() && key[0] != nullptr)
            {
                const float k0 = static_cast<float>(key[0][si]);
                const float k1 = (key.size() == 2 && key[1] != nullptr) ? static_cast<float>(key[1][si]) : k0;
                slot.keyLeft = k0;
                slot.keyRight = k1;
            }
            else
            {
                slot.keyLeft = 0.0f;
                slot.keyRight = 0.0f;
            }
        }
        writePending = toCopy;
        return srcOffset;
    }

    // Audio-thread stage 2: commits pre-cut and post-process samples together.
    template <typename Sample>
    void commitPostProcess(std::uint64_t generation, std::span<const Sample *const> wet,
                           CommitInfo info) noexcept
    {
        if (writePending == 0 || generation == 0 || currentGeneration() != generation)
        {
            writePending = 0;
            return;
        }
        const auto pub = published.load(std::memory_order_relaxed);
        for (std::size_t i = 0; i < writePending; ++i)
        {
            auto &slot = (*frames)[(pub + i) & mask];
            const auto si = info.sourceOffset + i;
            const float w0 = !wet.empty() && wet[0] ? static_cast<float>(wet[0][si]) : 0.0f;
            const float w1 = (wet.size() == 2 && wet[1]) ? static_cast<float>(wet[1][si]) : w0;
            slot.wetLeft = w0;
            slot.wetRight = w1;
            slot.flags = info.flags;
        }
        published.store(pub + writePending, std::memory_order_release);
        writePending = 0;
    }

    std::size_t read(std::uint64_t generation, std::span<MonitorSampleFrame> destination,
                     MonitorStreamInfo &info) noexcept
    {
        if (generation == 0 || currentGeneration() != generation || destination.empty())
            return 0;

        info.revision = stream.load(std::memory_order_acquire);
        info.format.sampleRate = rate.load(std::memory_order_relaxed);
        info.format.mainChannels = channels.load(std::memory_order_relaxed);

        const auto con = consumed.load(std::memory_order_relaxed);
        const auto pub = published.load(std::memory_order_acquire);
        const auto available = static_cast<std::size_t>(pub - con);
        const auto count = std::min(available, destination.size());
        for (std::size_t i = 0; i < count; ++i)
            destination[i] = (*frames)[(con + i) & mask];

        if (info.revision != stream.load(std::memory_order_acquire))
            return 0;

        consumed.store(con + count, std::memory_order_release);
        return count;
    }

  private:
    static_assert(std::atomic<std::uint64_t>::is_always_lock_free);
    static_assert(std::atomic<double>::is_always_lock_free);
    static_assert(std::atomic<std::size_t>::is_always_lock_free);

    std::unique_ptr<std::array<MonitorSampleFrame, capacity>> frames =
        std::make_unique<std::array<MonitorSampleFrame, capacity>>();
    alignas(64) std::atomic<std::uint64_t> published{0};
    alignas(64) std::atomic<std::uint64_t> consumed{0};
    alignas(64) std::atomic<std::uint64_t> requested{0};
    std::atomic<std::uint64_t> stream{1};
    std::atomic<double> rate{48000.0};
    std::atomic<std::size_t> channels{2};
    std::uint64_t lastGeneration{};
    std::size_t writePending{};
};
} // namespace spaceit::plugin
