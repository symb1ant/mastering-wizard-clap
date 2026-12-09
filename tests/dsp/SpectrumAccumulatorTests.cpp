// SPDX-License-Identifier: AGPL-3.0-or-later
#include "TonalTestSignals.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <numbers>

using mw::dsp::SpectrumAccumulator;
using namespace mw::dsp::tonal;

namespace
{
std::vector<float> sine (double frequency, double sampleRate, int count)
{
    std::vector<float> out (static_cast<size_t> (count));
    for (int i = 0; i < count; ++i)
        out[static_cast<size_t> (i)] = static_cast<float> (0.5 * std::sin (2.0 * std::numbers::pi * frequency * i / sampleRate));
    return out;
}
}

TEST_CASE ("Frames are counted with 50 percent overlap", "[dsp][spectrum]")
{
    SpectrumAccumulator acc;
    acc.prepare (48000.0);
    std::vector<float> silence (SpectrumAccumulator::fftSize - 1, 0.0f);
    acc.push (silence.data(), nullptr, static_cast<int> (silence.size()));
    CHECK (acc.framesAnalysed() == 0);

    acc.push (silence.data(), nullptr, 1);
    CHECK (acc.framesAnalysed() == 1);

    acc.push (silence.data(), nullptr, SpectrumAccumulator::hopSize * 3);
    CHECK (acc.framesAnalysed() == 4);
}

TEST_CASE ("A 1 kHz sine lands in the mid band", "[dsp][spectrum]")
{
    SpectrumAccumulator acc;
    acc.prepare (48000.0);
    const auto s = sine (1000.0, 48000.0, 48000 * 3);
    acc.push (s.data(), nullptr, static_cast<int> (s.size()));

    const auto e = acc.bandEnergies();
    const auto mid = e[3];
    for (size_t b = 0; b < numBands; ++b)
        if (b != 3)
            CHECK (10.0 * std::log10 (mid / e[b]) > 60.0);
}

TEST_CASE ("Results do not depend on push chunk size", "[dsp][spectrum]")
{
    const auto left = mw::test::colouredNoise (mw::test::Colour::pink, 48000.0, 3.0, 1);
    const auto right = mw::test::colouredNoise (mw::test::Colour::pink, 48000.0, 3.0, 2);
    const auto total = static_cast<int> (left.size());

    SpectrumAccumulator whole;
    whole.prepare (48000.0);
    whole.push (left.data(), right.data(), total);

    SpectrumAccumulator chunked;
    chunked.prepare (48000.0);
    for (int start = 0; start < total; start += 333)
    {
        const auto n = std::min (333, total - start);
        chunked.push (left.data() + start, right.data() + start, n);
    }

    REQUIRE (whole.framesAnalysed() == chunked.framesAnalysed());
    const auto a = whole.bandEnergies();
    const auto b = chunked.bandEnergies();
    for (size_t i = 0; i < numBands; ++i)
        CHECK (a[i] == Catch::Approx (b[i]).epsilon (1.0e-12));
}

TEST_CASE ("Stereo channels add power so out-of-phase content does not cancel", "[dsp][spectrum]")
{
    const auto left = sine (1000.0, 48000.0, 48000);
    std::vector<float> inverted (left.size());
    std::transform (left.begin(), left.end(), inverted.begin(), [] (float x) { return -x; });

    SpectrumAccumulator mono;
    mono.prepare (48000.0);
    mono.push (left.data(), nullptr, static_cast<int> (left.size()));

    SpectrumAccumulator stereo;
    stereo.prepare (48000.0);
    stereo.push (left.data(), inverted.data(), static_cast<int> (left.size()));

    CHECK (stereo.bandEnergies()[3] == Catch::Approx (2.0 * mono.bandEnergies()[3]).epsilon (1.0e-9));
}

TEST_CASE ("Reset clears accumulated spectrum", "[dsp][spectrum]")
{
    SpectrumAccumulator acc;
    acc.prepare (48000.0);
    const auto s = sine (1000.0, 48000.0, 48000);
    acc.push (s.data(), nullptr, static_cast<int> (s.size()));
    REQUIRE (acc.framesAnalysed() > 0);

    acc.reset();
    CHECK (acc.framesAnalysed() == 0);
    for (auto e : acc.bandEnergies())
        CHECK (std::fpclassify (e) == FP_ZERO);
}

TEST_CASE ("Band mapping follows the sample rate", "[dsp][spectrum]")
{
    SpectrumAccumulator acc;
    acc.prepare (96000.0);
    const auto s = sine (10000.0, 96000.0, 96000 * 2);
    acc.push (s.data(), nullptr, static_cast<int> (s.size()));
    const auto e = acc.bandEnergies();
    CHECK (std::max_element (e.begin(), e.end()) - e.begin() == 5);
}
