// SPDX-License-Identifier: AGPL-3.0-or-later
#include "util/StereoFifo.h"

#include <catch2/catch_test_macros.hpp>

#include <bit>
#include <chrono>
#include <cstdint>
#include <numeric>
#include <thread>
#include <vector>

using mw::util::StereoFifo;

namespace
{
bool same (float a, float b)
{
    return std::bit_cast<std::uint32_t> (a) == std::bit_cast<std::uint32_t> (b);
}
}

TEST_CASE ("StereoFifo rounds capacity up to a power of two", "[util][fifo]")
{
    CHECK (StereoFifo (1000).capacityFrames() == 1024);
    CHECK (StereoFifo (1024).capacityFrames() == 1024);
}

TEST_CASE ("StereoFifo preserves order across wrap-around", "[util][fifo]")
{
    StereoFifo fifo (8);
    float next = 0.0f;
    float expected = 0.0f;
    std::vector<float> l (5), r (5), outL (5), outR (5);

    for (int round = 0; round < 20; ++round)
    {
        for (int i = 0; i < 5; ++i)
        {
            l[static_cast<size_t> (i)] = next;
            r[static_cast<size_t> (i)] = -next;
            next += 1.0f;
        }
        REQUIRE (fifo.push (l.data(), r.data(), 5) == 5);
        REQUIRE (fifo.availableFrames() == 5);
        REQUIRE (fifo.pop (outL.data(), outR.data(), 5) == 5);
        for (int i = 0; i < 5; ++i)
        {
            REQUIRE (same (outL[static_cast<size_t> (i)], expected));
            REQUIRE (same (outR[static_cast<size_t> (i)], -expected));
            expected += 1.0f;
        }
    }
    CHECK (fifo.droppedFrames() == 0);
}

TEST_CASE ("StereoFifo drops and counts frames when full", "[util][fifo]")
{
    StereoFifo fifo (8);
    std::vector<float> l (12), r (12), outL (12), outR (12);
    std::iota (l.begin(), l.end(), 0.0f);

    CHECK (fifo.push (l.data(), r.data(), 12) == 8);
    CHECK (fifo.droppedFrames() == 4);
    CHECK (fifo.push (l.data(), r.data(), 3) == 0);
    CHECK (fifo.droppedFrames() == 7);

    CHECK (fifo.pop (outL.data(), outR.data(), 12) == 8);
    CHECK (same (outL[7], 7.0f));
}

TEST_CASE ("StereoFifo discardAll empties the queue", "[util][fifo]")
{
    StereoFifo fifo (16);
    std::vector<float> l (10, 1.0f), r (10, 1.0f);
    fifo.push (l.data(), r.data(), 10);
    fifo.discardAll();
    CHECK (fifo.availableFrames() == 0);
    CHECK (fifo.pop (l.data(), r.data(), 10) == 0);
}

TEST_CASE ("StereoFifo delivers every frame in order across threads", "[util][fifo]")
{
    StereoFifo fifo (256);
    constexpr int total = 500000;
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds (20);

    std::thread producer ([&]
    {
        std::vector<float> l (37), r (37);
        int sent = 0;
        while (sent < total && std::chrono::steady_clock::now() < deadline)
        {
            const auto space = fifo.capacityFrames() - fifo.availableFrames();
            const auto n = std::min ({ 37, total - sent, space });
            for (int i = 0; i < n; ++i)
            {
                l[static_cast<size_t> (i)] = static_cast<float> (sent + i);
                r[static_cast<size_t> (i)] = static_cast<float> (2 * (sent + i));
            }
            sent += fifo.push (l.data(), r.data(), n);
            if (n == 0)
                std::this_thread::yield();
        }
    });

    std::vector<float> l (64), r (64);
    int received = 0;
    bool ordered = true;
    while (received < total && ordered && std::chrono::steady_clock::now() < deadline)
    {
        const auto n = fifo.pop (l.data(), r.data(), 64);
        for (int i = 0; i < n; ++i)
        {
            ordered = ordered && same (l[static_cast<size_t> (i)], static_cast<float> (received + i))
                      && same (r[static_cast<size_t> (i)], static_cast<float> (2 * (received + i)));
        }
        received += n;
        if (n == 0)
            std::this_thread::yield();
    }
    producer.join();

    CHECK (ordered);
    CHECK (received == total);
    CHECK (fifo.droppedFrames() == 0);
}
