// SPDX-License-Identifier: AGPL-3.0-or-later
#include "wizard/LearnCompletion.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <limits>

using mw::wizard::LearnCompletion;
using Snapshot = mw::dsp::LoudnessMeter::Snapshot;

namespace
{
Snapshot steady (double seconds, double lufs = -12.0)
{
    Snapshot s;
    s.seconds = seconds;
    s.integrated = lufs;
    s.shortTermMax = lufs + 2.0;
    s.momentaryMax = lufs + 4.0;
    s.range = 5.0;
    s.truePeak = -1.0;
    return s;
}

double firstCompleteSecond (LearnCompletion& c, double (*lufsAt) (double))
{
    for (double t = 0.0; t <= 120.0; t += 0.1)
        if (c.update (steady (t, lufsAt (t))))
            return t;
    return -1.0;
}
}

TEST_CASE ("Learn completes once loudness has settled past the minimum time", "[wizard][learn]")
{
    LearnCompletion c;
    const auto t = firstCompleteSecond (c, [] (double) { return -12.0; });
    CHECK (t == Catch::Approx (20.0).margin (0.11));
    CHECK (c.complete());
    CHECK (c.progress() == Catch::Approx (1.0));
}

TEST_CASE ("Learn keeps listening while loudness is still moving", "[wizard][learn]")
{
    LearnCompletion c;
    const auto t = firstCompleteSecond (c, [] (double s) { return s < 30.0 ? -20.0 + s * 0.2 : -14.0; });
    CHECK (t > 38.0);
    CHECK (t < 41.0);
}

TEST_CASE ("Learn stops at the maximum even if loudness never settles", "[wizard][learn]")
{
    LearnCompletion c;
    const auto t = firstCompleteSecond (c, [] (double s) { return -30.0 + s * 0.5; });
    CHECK (t == Catch::Approx (60.0).margin (0.11));
}

TEST_CASE ("Learn never completes on silence", "[wizard][learn]")
{
    LearnCompletion c;
    Snapshot silent;
    for (double t = 0.0; t <= 120.0; t += 0.5)
    {
        silent.seconds = t;
        CHECK_FALSE (c.update (silent));
    }
    CHECK (c.progress() == Catch::Approx (0.0));
}

TEST_CASE ("A new peak restarts the settling time", "[wizard][learn]")
{
    LearnCompletion c;
    for (double t = 0.0; t < 15.0; t += 0.1)
        CHECK_FALSE (c.update (steady (t)));
    auto louder = steady (15.0);
    louder.truePeak = 0.0;
    CHECK_FALSE (c.update (louder));
    louder.seconds = 24.9;
    CHECK_FALSE (c.update (louder));
    louder.seconds = 25.0;
    CHECK (c.update (louder));
}

TEST_CASE ("Progress rises towards completion and reset clears it", "[wizard][learn]")
{
    LearnCompletion c;
    c.update (steady (0.0));
    c.update (steady (10.0));
    CHECK (c.progress() == Catch::Approx (0.5));
    c.reset();
    CHECK_FALSE (c.complete());
    CHECK (c.progress() == Catch::Approx (0.0));
}
