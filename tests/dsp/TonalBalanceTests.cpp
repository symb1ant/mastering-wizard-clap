// SPDX-License-Identifier: AGPL-3.0-or-later
#include "TonalTestSignals.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

using namespace mw::dsp::tonal;
using mw::test::Colour;

TEST_CASE ("Band table covers 20 Hz to 20 kHz without gaps", "[dsp][tonal]")
{
    CHECK (bands.front().low == Catch::Approx (20.0));
    CHECK (bands.back().high == Catch::Approx (20000.0));
    for (size_t b = 1; b < numBands; ++b)
        CHECK (bands[b].low == Catch::Approx (bands[b - 1].high));
}

TEST_CASE ("Equal energy per octave gives flat levels", "[dsp][tonal]")
{
    BandValues energies {};
    for (int b = 0; b < numBands; ++b)
        energies[static_cast<size_t> (b)] = 5.0 * bandOctaves (b);

    const auto levels = levelsFromEnergies (energies).value();
    for (auto v : levels)
        CHECK (v == Catch::Approx (0.0).margin (1.0e-9));
}

TEST_CASE ("Missing energy in any band gives no levels", "[dsp][tonal]")
{
    BandValues energies { 1.0, 1.0, 0.0, 1.0, 1.0, 1.0 };
    CHECK_FALSE (levelsFromEnergies (energies).has_value());
}

TEST_CASE ("Compare removes the reference tilt", "[dsp][tonal]")
{
    const ReferenceCurve tilted { -1.5 };
    const auto report = compare (referenceLevels (tilted), tilted);
    for (auto v : report.differenceDb)
        CHECK (v == Catch::Approx (0.0).margin (1.0e-9));
    CHECK (report.tiltDbPerOctave == Catch::Approx (0.0).margin (1.0e-9));

    const auto againstPink = compare (referenceLevels (tilted), ReferenceCurve {});
    CHECK (againstPink.tiltDbPerOctave == Catch::Approx (-1.5).margin (1.0e-9));
}

TEST_CASE ("Pink noise reads flat against the default reference", "[dsp][tonal]")
{
    const auto rate = GENERATE (44100.0, 48000.0);
    INFO ("sample rate " << rate);
    const auto report = compare (mw::test::measureLevels (Colour::pink, rate), ReferenceCurve {});

    for (size_t b = 0; b < numBands; ++b)
    {
        INFO (bands[b].name);
        CHECK (std::abs (report.differenceDb[b]) < 1.0);
    }
    CHECK (std::abs (report.tiltDbPerOctave) < 0.3);
}

TEST_CASE ("White and brown noise read as their expected tilt", "[dsp][tonal]")
{
    struct Case
    {
        Colour colour;
        double expectedTilt;
    };
    const auto c = GENERATE (Case { Colour::white, 3.0 }, Case { Colour::brown, -3.0 });
    INFO ((c.colour == Colour::white ? "white" : "brown"));

    const auto measured = compare (mw::test::measureLevels (c.colour, 48000.0), ReferenceCurve {});
    const auto expected = compare (mw::test::expectedLevels (c.colour), ReferenceCurve {});

    for (size_t b = 0; b < numBands; ++b)
    {
        INFO (bands[b].name);
        CHECK (measured.differenceDb[b] == Catch::Approx (expected.differenceDb[b]).margin (1.0));
    }
    CHECK (measured.tiltDbPerOctave == Catch::Approx (c.expectedTilt).margin (0.5));
}

TEST_CASE ("High shelf on pink noise lifts presence and air", "[dsp][tonal]")
{
    const auto report = compare (mw::test::measureLevels (Colour::pinkHighShelf, 48000.0), ReferenceCurve {});
    const auto& d = report.differenceDb;
    const auto top = (d[4] + d[5]) / 2.0;
    const auto bottom = (d[0] + d[1]) / 2.0;
    CHECK (top - bottom == Catch::Approx (mw::test::shelfGainDb).margin (1.0));
    CHECK (report.tiltDbPerOctave > 0.5);
}
