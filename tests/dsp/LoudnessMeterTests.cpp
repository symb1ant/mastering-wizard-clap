// SPDX-License-Identifier: AGPL-3.0-or-later
#include "TestSignals.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>

using mw::test::measure;
using mw::test::StereoSignal;

namespace
{
constexpr double sampleRate = 48000.0;

bool isExactlyZero (double v)
{
    return std::fpclassify (v) == FP_ZERO;
}
}

TEST_CASE ("Result is independent of block size", "[dsp][loudness]")
{
    StereoSignal signal;
    signal.appendSine (5.0, -18.0, 440.0);
    const auto a = measure (signal, 64);
    const auto b = measure (signal, 1001);
    CHECK (a.integratedLufs() == Catch::Approx (b.integratedLufs()).margin (1.0e-9));
    CHECK (a.shortTermMaxLufs() == Catch::Approx (b.shortTermMaxLufs()).margin (1.0e-9));
}

TEST_CASE ("Absolute gate rejects programme below -70 LUFS", "[dsp][loudness]")
{
    StereoSignal quiet;
    quiet.appendSine (10.0, -72.0);
    CHECK (std::isinf (measure (quiet).integratedLufs()));

    StereoSignal justAbove;
    justAbove.appendSine (10.0, -68.0);
    CHECK (measure (justAbove).integratedLufs() == Catch::Approx (-68.0).margin (0.1));
}

TEST_CASE ("Silence padding only affects boundary blocks", "[dsp][loudness]")
{
    StereoSignal signal;
    signal.appendSilence (10.0);
    signal.appendSine (10.0, -23.0);
    signal.appendSilence (10.0);
    CHECK (measure (signal).integratedLufs() == Catch::Approx (-23.0).margin (0.25));
}

TEST_CASE ("Silence reads negative infinity", "[dsp][loudness]")
{
    StereoSignal signal;
    signal.appendSilence (5.0);
    const auto meter = measure (signal);
    CHECK (std::isinf (meter.integratedLufs()));
    CHECK (std::isinf (meter.truePeakDbtp()));
}

TEST_CASE ("Loudness range of -20/-30 dBFS steps is 10 LU (EBU 3342 case 1)", "[dsp][loudness]")
{
    StereoSignal signal;
    signal.appendSine (20.0, -20.0);
    signal.appendSine (20.0, -30.0);
    const auto meter = measure (signal);
    CHECK (meter.loudnessRangeLu() == Catch::Approx (10.0).margin (1.0));
    CHECK (meter.shortTermMaxLufs() == Catch::Approx (-20.0).margin (0.1));
}

TEST_CASE ("Loudness range of -20/-15 dBFS steps is 5 LU (EBU 3342 case 2)", "[dsp][loudness]")
{
    StereoSignal signal;
    signal.appendSine (20.0, -20.0);
    signal.appendSine (20.0, -15.0);
    CHECK (measure (signal).loudnessRangeLu() == Catch::Approx (5.0).margin (1.0));
}

TEST_CASE ("Meter reports true peak of loudest channel", "[dsp][loudness]")
{
    StereoSignal signal;
    signal.appendSine (2.0, -6.0);
    for (auto& s : signal.right)
        s *= 0.5f;
    CHECK (measure (signal).truePeakDbtp() == Catch::Approx (-6.0).margin (0.1));
}

TEST_CASE ("Live momentary and short-term follow the most recent audio", "[dsp][loudness]")
{
    StereoSignal signal;
    signal.appendSine (5.0, -20.0);
    signal.appendSine (5.0, -30.0);
    const auto meter = measure (signal);

    CHECK (meter.momentaryLufs() == Catch::Approx (-30.0).margin (0.1));
    CHECK (meter.shortTermLufs() == Catch::Approx (-30.0).margin (0.1));
    CHECK (meter.momentaryMaxLufs() == Catch::Approx (-20.0).margin (0.1));
    CHECK (meter.shortTermMaxLufs() == Catch::Approx (-20.0).margin (0.1));
}

TEST_CASE ("Live values are negative infinity until their window fills", "[dsp][loudness]")
{
    StereoSignal signal;
    signal.appendSine (0.35, -20.0);
    auto meter = measure (signal);
    CHECK (std::isinf (meter.momentaryLufs()));
    CHECK (std::isinf (meter.shortTermLufs()));

    signal.appendSine (0.1, -20.0);
    meter = measure (signal);
    CHECK (meter.momentaryLufs() == Catch::Approx (-20.0).margin (0.1));
    CHECK (std::isinf (meter.shortTermLufs()));
}

TEST_CASE ("Measured seconds counts processed samples", "[dsp][loudness]")
{
    StereoSignal signal;
    signal.appendSine (2.5, -20.0);
    CHECK (measure (signal).measuredSeconds() == Catch::Approx (2.5));
}

TEST_CASE ("Reset clears all measurements", "[dsp][loudness]")
{
    StereoSignal signal;
    signal.appendSine (5.0, -20.0);
    auto meter = measure (signal);
    REQUIRE (std::isfinite (meter.integratedLufs()));

    meter.reset();
    CHECK (std::isinf (meter.integratedLufs()));
    CHECK (std::isinf (meter.momentaryMaxLufs()));
    CHECK (std::isinf (meter.truePeakDbtp()));
    CHECK (isExactlyZero (meter.measuredSeconds()));
    CHECK (isExactlyZero (meter.loudnessRangeLu()));
}

TEST_CASE ("Very long programme does not overflow or drift", "[dsp][loudness]")
{
    mw::dsp::LoudnessMeter meter;
    meter.prepare (sampleRate, 2);

    StereoSignal minute;
    minute.appendSine (60.0, -23.0);
    const float* channels[] = { minute.left.data(), minute.right.data() };
    for (int m = 0; m < 10; ++m)
        meter.process (channels, static_cast<int> (minute.left.size()));

    CHECK (meter.measuredSeconds() == Catch::Approx (600.0));
    CHECK (meter.integratedLufs() == Catch::Approx (-23.0).margin (0.1));
    CHECK (meter.loudnessRangeLu() == Catch::Approx (0.0).margin (0.1));
}

TEST_CASE ("Snapshot matches individual readings", "[dsp][loudness]")
{
    StereoSignal signal;
    signal.appendSine (5.0, -20.0);
    const auto meter = measure (signal);
    const auto s = meter.snapshot();

    CHECK (s.momentary == Catch::Approx (meter.momentaryLufs()));
    CHECK (s.shortTerm == Catch::Approx (meter.shortTermLufs()));
    CHECK (s.integrated == Catch::Approx (meter.integratedLufs()));
    CHECK (s.momentaryMax == Catch::Approx (meter.momentaryMaxLufs()));
    CHECK (s.shortTermMax == Catch::Approx (meter.shortTermMaxLufs()));
    CHECK (s.range == Catch::Approx (meter.loudnessRangeLu()));
    CHECK (s.truePeak == Catch::Approx (meter.truePeakDbtp()));
    CHECK (s.seconds == Catch::Approx (5.0));
}
