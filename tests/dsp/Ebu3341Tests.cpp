// SPDX-License-Identifier: AGPL-3.0-or-later
#include "TestSignals.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <cmath>
#include <limits>
#include <numbers>

namespace ebu = mw::test::ebu3341;
using mw::test::measure;

namespace
{
constexpr double toleranceLu = 0.1;
}

TEST_CASE ("EBU 3341 case 1: -23 dBFS sine reads -23 LUFS M, S and I", "[ebu3341]")
{
    const auto rate = GENERATE (44100.0, 48000.0, 96000.0);
    INFO ("sample rate " << rate);
    const auto meter = measure (ebu::case1 (rate));

    CHECK (meter.momentaryLufs() == Catch::Approx (-23.0).margin (toleranceLu));
    CHECK (meter.shortTermLufs() == Catch::Approx (-23.0).margin (toleranceLu));
    CHECK (meter.integratedLufs() == Catch::Approx (-23.0).margin (toleranceLu));
    CHECK (meter.loudnessRangeLu() == Catch::Approx (0.0).margin (toleranceLu));
}

TEST_CASE ("EBU 3341 case 2: -33 dBFS sine reads -33 LUFS M, S and I", "[ebu3341]")
{
    const auto meter = measure (ebu::case2());
    CHECK (meter.momentaryLufs() == Catch::Approx (-33.0).margin (toleranceLu));
    CHECK (meter.shortTermLufs() == Catch::Approx (-33.0).margin (toleranceLu));
    CHECK (meter.integratedLufs() == Catch::Approx (-33.0).margin (toleranceLu));
}

TEST_CASE ("EBU 3341 case 3: relative gate gives -23 LUFS", "[ebu3341]")
{
    const auto rate = GENERATE (44100.0, 48000.0, 96000.0);
    INFO ("sample rate " << rate);
    CHECK (measure (ebu::case3 (rate)).integratedLufs() == Catch::Approx (-23.0).margin (toleranceLu));
}

TEST_CASE ("EBU 3341 case 4: absolute and relative gates give -23 LUFS", "[ebu3341]")
{
    CHECK (measure (ebu::case4()).integratedLufs() == Catch::Approx (-23.0).margin (toleranceLu));
}

TEST_CASE ("EBU 3341 case 5: -26/-20/-26 dBFS gives -23 LUFS", "[ebu3341]")
{
    CHECK (measure (ebu::case5()).integratedLufs() == Catch::Approx (-23.0).margin (toleranceLu));
}

TEST_CASE ("EBU 3341 case 9: pulsed tone gives constant -23 LUFS short-term", "[ebu3341]")
{
    const auto signal = ebu::case9();
    mw::dsp::LoudnessMeter meter;
    meter.prepare (signal.sampleRate, 2);

    const auto settled = static_cast<int> (3.0 * signal.sampleRate);
    double lowest = std::numeric_limits<double>::infinity();
    double highest = -std::numeric_limits<double>::infinity();
    mw::test::feed (meter, signal, 480, [&] (const mw::dsp::LoudnessMeter& m, int position)
    {
        if (position < settled)
            return;
        lowest = std::min (lowest, m.shortTermLufs());
        highest = std::max (highest, m.shortTermLufs());
    });

    CHECK (lowest == Catch::Approx (-23.0).margin (toleranceLu));
    CHECK (highest == Catch::Approx (-23.0).margin (toleranceLu));
}

TEST_CASE ("400 ms burst reads -23 LUFS momentary max at any alignment", "[ebu3341]")
{
    const auto lead = GENERATE (1.0, 1.0013, 1.005, 1.0099);
    INFO ("burst starts at " << lead << " s");
    const auto meter = measure (ebu::burst (lead, 0.4));
    CHECK (meter.momentaryMaxLufs() == Catch::Approx (-23.0).margin (toleranceLu));
}

TEST_CASE ("3 s burst reads -23 LUFS short-term max at any alignment", "[ebu3341]")
{
    const auto lead = GENERATE (1.0, 1.0013, 1.005, 1.0099);
    INFO ("burst starts at " << lead << " s");
    const auto meter = measure (ebu::burst (lead, 3.0));
    CHECK (meter.shortTermMaxLufs() == Catch::Approx (-23.0).margin (toleranceLu));
}

TEST_CASE ("True peak of known signals within +0.2/-0.4 dB", "[ebu3341][truepeak]")
{
    struct Case
    {
        double rate;
        double frequency;
        double phase;
        double amplitudeDbfs;
        double expectedDbtp;
    };

    const auto c = GENERATE (Case { 48000.0, 1000.0, 0.0, -6.0, -6.0 },
                             Case { 48000.0, 12000.0, std::numbers::pi / 4.0, 0.0, 0.0 },
                             Case { 48000.0, 12000.0, std::numbers::pi / 4.0, -6.0, -6.0 },
                             Case { 44100.0, 11025.0, std::numbers::pi / 4.0, 0.0, 0.0 },
                             Case { 96000.0, 24000.0, std::numbers::pi / 4.0, -3.0, -3.0 });
    INFO (c.frequency << " Hz at " << c.rate << " Hz, phase " << c.phase << ", " << c.amplitudeDbfs << " dBFS");

    mw::test::StereoSignal signal (c.rate);
    const auto amplitude = std::pow (10.0, c.amplitudeDbfs / 20.0);
    const auto count = static_cast<size_t> (c.rate);
    for (size_t i = 0; i < count; ++i)
    {
        const auto s = static_cast<float> (amplitude * std::sin (2.0 * std::numbers::pi * c.frequency * static_cast<double> (i) / c.rate + c.phase));
        signal.left.push_back (s);
        signal.right.push_back (s);
    }

    const auto measured = measure (signal).truePeakDbtp();
    CHECK (measured <= c.expectedDbtp + 0.2);
    CHECK (measured >= c.expectedDbtp - 0.4);
}
