// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <vector>

namespace mw::util
{
class StereoFifo
{
public:
    explicit StereoFifo (int minimumCapacityFrames)
    {
        while (capacity < minimumCapacityFrames)
            capacity <<= 1;
        mask = capacity - 1;
        left.assign (static_cast<size_t> (capacity), 0.0f);
        right.assign (static_cast<size_t> (capacity), 0.0f);
    }

    int capacityFrames() const noexcept { return capacity; }

    int push (const float* l, const float* r, int numFrames) noexcept
    {
        const auto write = writeCount.load (std::memory_order_relaxed);
        const auto read = readCount.load (std::memory_order_acquire);
        const auto space = static_cast<int> (static_cast<std::uint64_t> (capacity) - (write - read));
        const auto count = std::min (numFrames, space);

        for (int i = 0; i < count; ++i)
        {
            const auto slot = static_cast<size_t> ((write + static_cast<std::uint64_t> (i)) & static_cast<std::uint64_t> (mask));
            left[slot] = l[i];
            right[slot] = r[i];
        }

        writeCount.store (write + static_cast<std::uint64_t> (count), std::memory_order_release);
        if (count < numFrames)
            dropped.fetch_add (static_cast<std::uint64_t> (numFrames - count), std::memory_order_relaxed);
        return count;
    }

    int pop (float* l, float* r, int maxFrames) noexcept
    {
        const auto read = readCount.load (std::memory_order_relaxed);
        const auto write = writeCount.load (std::memory_order_acquire);
        const auto count = std::min (maxFrames, static_cast<int> (write - read));

        for (int i = 0; i < count; ++i)
        {
            const auto slot = static_cast<size_t> ((read + static_cast<std::uint64_t> (i)) & static_cast<std::uint64_t> (mask));
            l[i] = left[slot];
            r[i] = right[slot];
        }

        readCount.store (read + static_cast<std::uint64_t> (count), std::memory_order_release);
        return count;
    }

    void discardAll() noexcept
    {
        readCount.store (writeCount.load (std::memory_order_acquire), std::memory_order_release);
    }

    int availableFrames() const noexcept
    {
        return static_cast<int> (writeCount.load (std::memory_order_acquire) - readCount.load (std::memory_order_acquire));
    }

    std::uint64_t droppedFrames() const noexcept { return dropped.load (std::memory_order_relaxed); }

private:
    int capacity = 1;
    int mask = 0;
    std::vector<float> left;
    std::vector<float> right;
    std::atomic<std::uint64_t> writeCount { 0 };
    std::atomic<std::uint64_t> readCount { 0 };
    std::atomic<std::uint64_t> dropped { 0 };
};
}
