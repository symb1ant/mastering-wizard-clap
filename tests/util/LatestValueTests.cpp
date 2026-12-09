// SPDX-License-Identifier: AGPL-3.0-or-later
#include "util/LatestValue.h"

#include <catch2/catch_test_macros.hpp>

#include <atomic>
#include <thread>

namespace
{
struct Pair
{
    long long a = 0;
    long long b = 0;
};
}

TEST_CASE ("LatestValue starts with a default value and nothing fresh", "[util]")
{
    mw::util::LatestValue<Pair> value;
    Pair out { 9, 9 };
    CHECK_FALSE (value.read (out));
    CHECK (out.a == 0);
    CHECK (out.b == 0);
}

TEST_CASE ("LatestValue returns the most recent publish", "[util]")
{
    mw::util::LatestValue<Pair> value;
    value.publish ({ 1, 2 });
    value.publish ({ 3, 6 });

    Pair out;
    CHECK (value.read (out));
    CHECK (out.a == 3);

    CHECK_FALSE (value.read (out));
    CHECK (out.a == 3);

    value.publish ({ 4, 8 });
    CHECK (value.read (out));
    CHECK (out.a == 4);
}

TEST_CASE ("LatestValue never tears or goes backwards across threads", "[util]")
{
    mw::util::LatestValue<Pair> value;
    constexpr long long count = 200000;
    std::atomic<bool> done { false };

    std::thread producer ([&]
    {
        for (long long i = 1; i <= count; ++i)
            value.publish ({ i, 2 * i });
        done = true;
    });

    long long last = 0;
    bool torn = false;
    bool backwards = false;
    Pair out;
    while (! done || value.read (out))
    {
        value.read (out);
        torn = torn || out.b != 2 * out.a;
        backwards = backwards || out.a < last;
        last = out.a;
    }
    producer.join();
    value.read (out);

    CHECK_FALSE (torn);
    CHECK_FALSE (backwards);
    CHECK (out.a == count);
}
