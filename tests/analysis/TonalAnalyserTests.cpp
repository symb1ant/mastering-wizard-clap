// SPDX-License-Identifier: AGPL-3.0-or-later
#include "analysis/TonalAnalyser.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <bit>
#include <chrono>
#include <cstdint>
#include <thread>
#include <vector>

using mw::analysis::CapturedAudio;
using mw::analysis::TonalAnalyser;
using mw::analysis::TonalSnapshot;

namespace
{
constexpr double rate = 1000.0;

void pushRamp (TonalAnalyser& analyser, int from, int count)
{
    std::vector<float> left (static_cast<size_t> (count)), right (static_cast<size_t> (count));
    for (int i = 0; i < count; ++i)
    {
        left[static_cast<size_t> (i)] = static_cast<float> (from + i);
        right[static_cast<size_t> (i)] = -static_cast<float> (from + i);
    }
    analyser.push (left.data(), right.data(), count);
}

void waitForWorker()
{
    std::this_thread::sleep_for (std::chrono::milliseconds (120));
}

bool same (float a, float b)
{
    return std::bit_cast<std::uint32_t> (a) == std::bit_cast<std::uint32_t> (b);
}
}

TEST_CASE ("Capture keeps the most recent audio of the session", "[analysis][capture]")
{
    TonalAnalyser analyser (2.0);
    analyser.prepare (rate);
    analyser.beginSession (1);
    waitForWorker();

    pushRamp (analyser, 0, 1500);
    waitForWorker();
    pushRamp (analyser, 1500, 1500);
    waitForWorker();

    CapturedAudio captured;
    REQUIRE (analyser.copyCapture (1, captured));
    CHECK (captured.sampleRate == Catch::Approx (rate));
    REQUIRE (captured.left.size() == 2000);
    for (size_t i = 0; i < captured.left.size(); ++i)
    {
        REQUIRE (same (captured.left[i], static_cast<float> (1000 + i)));
        REQUIRE (same (captured.right[i], -static_cast<float> (1000 + i)));
    }
}

TEST_CASE ("Capture belongs to one session", "[analysis][capture]")
{
    TonalAnalyser analyser (2.0);
    analyser.prepare (rate);
    analyser.beginSession (1);
    waitForWorker();
    pushRamp (analyser, 0, 500);
    waitForWorker();

    CapturedAudio captured;
    CHECK_FALSE (analyser.copyCapture (2, captured));

    analyser.beginSession (2);
    waitForWorker();
    CHECK_FALSE (analyser.copyCapture (2, captured));
    CHECK_FALSE (analyser.copyCapture (1, captured));

    pushRamp (analyser, 9000, 300);
    waitForWorker();
    REQUIRE (analyser.copyCapture (2, captured));
    REQUIRE (captured.left.size() == 300);
    CHECK (same (captured.left.front(), 9000.0f));
}
