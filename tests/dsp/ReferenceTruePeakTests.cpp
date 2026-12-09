// SPDX-License-Identifier: AGPL-3.0-or-later
#include "dsp/ReferenceTruePeak.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <numbers>
#include <vector>

namespace
{
std::vector<float> sine (double frequency, double sampleRate, double amplitude, double phase, int count)
{
    std::vector<float> out (static_cast<size_t> (count));
    for (int i = 0; i < count; ++i)
        out[static_cast<size_t> (i)] = static_cast<float> (amplitude * std::sin (2.0 * std::numbers::pi * frequency * i / sampleRate + phase));
    return out;
}
}

TEST_CASE ("Reference true peak recovers the fs/4 inter-sample peak", "[dsp][refpeak]")
{
    const mw::dsp::ReferenceTruePeak reference;
    const auto s = sine (12000.0, 48000.0, 1.0, std::numbers::pi / 4.0, 4800);
    const float* channels[] = { s.data() };
    CHECK (reference.peakDbtp (channels, 1, 4800) == Catch::Approx (0.0).margin (0.02));
}

TEST_CASE ("Reference true peak of a low sine equals its amplitude", "[dsp][refpeak]")
{
    const mw::dsp::ReferenceTruePeak reference;
    const auto s = sine (997.0, 48000.0, 0.5, 0.3, 48000);
    const float* channels[] = { s.data() };
    CHECK (reference.peakDbtp (channels, 1, 48000) == Catch::Approx (-6.02).margin (0.01));
}

TEST_CASE ("Reference true peak takes the loudest channel", "[dsp][refpeak]")
{
    const mw::dsp::ReferenceTruePeak reference;
    const auto quiet = sine (1000.0, 48000.0, 0.1, 0.0, 4800);
    const auto loud = sine (1000.0, 48000.0, 0.8, 0.0, 4800);
    const float* channels[] = { quiet.data(), loud.data() };
    CHECK (reference.peakDbtp (channels, 2, 4800) == Catch::Approx (20.0 * std::log10 (0.8)).margin (0.01));
}
