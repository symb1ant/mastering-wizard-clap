// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <array>
#include <atomic>
#include <type_traits>

namespace mw::util
{
template <typename T>
class LatestValue
{
    static_assert (std::is_trivially_copyable_v<T>);

public:
    void publish (const T& value) noexcept
    {
        buffers[static_cast<size_t> (writeIndex)] = value;
        const auto previous = shared.exchange (writeIndex | freshBit, std::memory_order_acq_rel);
        writeIndex = previous & indexMask;
    }

    bool read (T& out) noexcept
    {
        const bool fresh = (shared.load (std::memory_order_relaxed) & freshBit) != 0;
        if (fresh)
            readIndex = shared.exchange (readIndex, std::memory_order_acq_rel) & indexMask;
        out = buffers[static_cast<size_t> (readIndex)];
        return fresh;
    }

private:
    static constexpr int indexMask = 3;
    static constexpr int freshBit = 4;

    std::array<T, 3> buffers {};
    std::atomic<int> shared { 1 };
    int writeIndex = 0;
    int readIndex = 2;
};
}
