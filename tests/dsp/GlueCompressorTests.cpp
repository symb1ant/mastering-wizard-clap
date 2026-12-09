// SPDX-License-Identifier: AGPL-3.0-or-later
#include "dsp/GlueCompressor.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <bit>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <vector>

using mw::dsp::GlueCompressor;

namespace
{
constexpr double rate = 48000.0;

struct Stereo
{
    std::vector<float> left;
    std::vector<float> right;
};

Stereo sine (double frequency, double amplitudeDbfs, double seconds)
{
    const auto amplitude = std::pow (10.0, amplitudeDbfs / 20.0);
    const auto count = static_cast<size_t> (seconds * rate);
    Stereo s { std::vector<float> (count), std::vector<float> (count) };
    for (size_t i = 0; i < count; ++i)
        s.left[i] = s.right[i] = static_cast<float> (amplitude * std::sin (2.0 * std::numbers::pi * frequency * static_cast<double> (i) / rate));
    return s;
}

GlueCompressor make (const GlueCompressor::Settings& settings)
{
    GlueCompressor c;
    c.setSettings (settings);
    c.prepare (rate, 2);
    return c;
}

std::vector<double> runAndTrace (GlueCompressor& c, Stereo& s)
{
    std::vector<double> trace;
    trace.reserve (s.left.size());
    for (size_t i = 0; i < s.left.size(); ++i)
    {
        float* channels[] = { s.left.data() + i, s.right.data() + i };
        c.process (channels, 1);
        trace.push_back (c.gainReductionDb());
    }
    return trace;
}

double timeToFraction (const std::vector<double>& trace, size_t start, double from, double to, double fraction)
{
    const double goal = from + (to - from) * fraction;
    for (size_t i = start; i < trace.size(); ++i)
        if ((to < from && trace[i] <= goal) || (to > from && trace[i] >= goal))
            return static_cast<double> (i - start) / rate * 1000.0;
    return -1.0;
}
}

TEST_CASE ("Static curve: no gain change below the knee, ratio slope above it", "[dsp][comp]")
{
    GlueCompressor::Settings s;
    s.thresholdDb = -20.0;
    s.ratio = 4.0;
    s.kneeDb = 6.0;

    CHECK (GlueCompressor::staticGainDb (-40.0, s) == Catch::Approx (0.0));
    CHECK (GlueCompressor::staticGainDb (-23.0, s) == Catch::Approx (0.0));
    CHECK (GlueCompressor::staticGainDb (-20.0, s) == Catch::Approx (-0.75 * 3.0 * 3.0 / 12.0));
    CHECK (GlueCompressor::staticGainDb (-8.0, s) == Catch::Approx (-9.0));
}

TEST_CASE ("Static curve is continuous through the knee", "[dsp][comp]")
{
    GlueCompressor::Settings s;
    s.thresholdDb = -18.0;
    s.ratio = 3.0;
    s.kneeDb = GENERATE (0.0, 4.0, 12.0);

    double previous = GlueCompressor::staticGainDb (-40.0, s);
    double largestStep = 0.0;
    for (double level = -40.0; level <= 0.0; level += 0.01)
    {
        const double g = GlueCompressor::staticGainDb (level, s);
        largestStep = std::max (largestStep, std::abs (g - previous));
        previous = g;
    }
    CHECK (largestStep < 0.01);
}

TEST_CASE ("Steady sines settle on the static curve", "[dsp][comp]")
{
    GlueCompressor::Settings s;
    s.thresholdDb = -20.0;
    s.ratio = 3.0;
    s.kneeDb = 6.0;

    const auto amplitudeDbfs = GENERATE (-30.0, -20.0, -17.0, -14.0, -6.0, -1.0);
    INFO ("sine at " << amplitudeDbfs << " dBFS");

    auto c = make (s);
    auto signal = sine (1000.0, amplitudeDbfs, 2.0);
    float* channels[] = { signal.left.data(), signal.right.data() };
    c.process (channels, static_cast<int> (signal.left.size()));

    const double rmsDb = amplitudeDbfs - 10.0 * std::log10 (2.0);
    const double expected = GlueCompressor::staticGainDb (rmsDb, s);
    CHECK (c.gainReductionDb() == Catch::Approx (expected).margin (0.2));

    double peak = 0.0;
    for (size_t i = signal.left.size() - 480; i < signal.left.size(); ++i)
        peak = std::max (peak, static_cast<double> (std::abs (signal.left[i])));
    CHECK (20.0 * std::log10 (peak) == Catch::Approx (amplitudeDbfs + expected).margin (0.2));
}

TEST_CASE ("Attack and release follow their time constants", "[dsp][comp]")
{
    GlueCompressor::Settings s;
    s.thresholdDb = -30.0;
    s.ratio = 4.0;
    s.kneeDb = 0.0;
    s.attackMs = 50.0;
    s.releaseMs = 300.0;
    auto c = make (s);

    auto signal = sine (1000.0, -60.0, 0.5);
    auto loud = sine (1000.0, -6.0, 1.5);
    auto quiet = sine (1000.0, -60.0, 2.0);
    signal.left.insert (signal.left.end(), loud.left.begin(), loud.left.end());
    signal.right.insert (signal.right.end(), loud.right.begin(), loud.right.end());
    signal.left.insert (signal.left.end(), quiet.left.begin(), quiet.left.end());
    signal.right.insert (signal.right.end(), quiet.right.begin(), quiet.right.end());

    const auto trace = runAndTrace (c, signal);
    const auto attackStart = static_cast<size_t> (0.5 * rate);
    const auto releaseStart = static_cast<size_t> (2.0 * rate);
    const double full = trace[releaseStart - 1];
    REQUIRE (full == Catch::Approx (GlueCompressor::staticGainDb (-6.0 - 10.0 * std::log10 (2.0), s)).margin (0.2));

    const double attack63 = timeToFraction (trace, attackStart, 0.0, full, 1.0 - std::exp (-1.0));
    const double release63 = timeToFraction (trace, releaseStart, full, 0.0, 1.0 - std::exp (-1.0));
    INFO ("attack 63% after " << attack63 << " ms, release 63% after " << release63 << " ms");
    CHECK (attack63 == Catch::Approx (50.0).epsilon (0.15));
    CHECK (release63 == Catch::Approx (300.0).epsilon (0.15));
}

TEST_CASE ("Sidechain high-pass reduces response to low frequencies", "[dsp][comp]")
{
    GlueCompressor::Settings s;
    s.thresholdDb = -30.0;
    s.ratio = 4.0;

    auto reductionAt = [&] (double sidechainHz)
    {
        s.sidechainHz = sidechainHz;
        auto c = make (s);
        auto signal = sine (40.0, -10.0, 2.0);
        float* channels[] = { signal.left.data(), signal.right.data() };
        c.process (channels, static_cast<int> (signal.left.size()));
        return c.gainReductionDb();
    };

    const double open = reductionAt (20.0);
    const double filtered = reductionAt (150.0);
    INFO ("20 Hz sidechain: " << open << " dB, 150 Hz sidechain: " << filtered << " dB");
    CHECK (filtered > open + 6.0);
}

TEST_CASE ("Makeup gain is applied exactly once settled", "[dsp][comp]")
{
    GlueCompressor::Settings s;
    s.thresholdDb = 0.0;
    s.kneeDb = 0.0;
    s.makeupDb = 6.0;
    auto c = make (s);

    std::vector<float> left (24000, 0.1f), right (24000, 0.1f);
    float* channels[] = { left.data(), right.data() };
    c.process (channels, 24000);
    CHECK (20.0 * std::log10 (left.back() / 0.1) == Catch::Approx (6.0).margin (0.001));
}

TEST_CASE ("Ratio is limited to 1.5 to 4", "[dsp][comp]")
{
    GlueCompressor::Settings s;
    s.ratio = 10.0;
    CHECK (GlueCompressor::clamp (s).ratio == Catch::Approx (4.0));
    s.ratio = 1.0;
    CHECK (GlueCompressor::clamp (s).ratio == Catch::Approx (1.5));
}

TEST_CASE ("Bypassed compressor passes audio through untouched", "[dsp][comp]")
{
    GlueCompressor::Settings s;
    s.thresholdDb = -40.0;
    GlueCompressor c;
    c.setSettings (s);
    c.setBypassed (true);
    c.prepare (rate, 2);
    REQUIRE (c.isPassingThrough());

    auto signal = sine (1000.0, -3.0, 0.1);
    const auto original = signal.left;
    float* channels[] = { signal.left.data(), signal.right.data() };
    c.process (channels, static_cast<int> (signal.left.size()));
    for (size_t i = 0; i < original.size(); ++i)
        REQUIRE (std::bit_cast<std::uint32_t> (signal.left[i]) == std::bit_cast<std::uint32_t> (original[i]));
}
