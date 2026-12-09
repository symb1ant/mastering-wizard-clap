// SPDX-License-Identifier: AGPL-3.0-or-later
#include "dsp/PinkNoise.h"
#include "dsp/ReferenceTruePeak.h"
#include "dsp/TruePeakLimiter.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <bit>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <string>
#include <vector>

using mw::dsp::TruePeakLimiter;

namespace
{
struct Stereo
{
    std::vector<float> left;
    std::vector<float> right;
};

enum class Kind
{
    sine,
    square,
    interSample,
    transients,
    pink
};

const char* name (Kind k)
{
    switch (k)
    {
        case Kind::sine: return "sine";
        case Kind::square: return "square";
        case Kind::interSample: return "fs/4 at 45 degrees";
        case Kind::transients: return "transients";
        case Kind::pink: return "pink";
    }
    return "";
}

Stereo makeSignal (Kind kind, double rate, double seconds)
{
    const auto count = static_cast<size_t> (seconds * rate);
    Stereo s { std::vector<float> (count), std::vector<float> (count) };
    mw::dsp::PinkNoise noiseL (3), noiseR (4);
    for (size_t i = 0; i < count; ++i)
    {
        const double t = static_cast<double> (i) / rate;
        double l = 0.0, r = 0.0;
        switch (kind)
        {
            case Kind::sine:
                l = std::sin (2.0 * std::numbers::pi * 1000.0 * t);
                r = std::sin (2.0 * std::numbers::pi * 1500.0 * t);
                break;
            case Kind::square:
                l = std::sin (2.0 * std::numbers::pi * 997.0 * t) >= 0.0 ? 1.0 : -1.0;
                r = -l;
                break;
            case Kind::interSample:
                l = r = std::sin (2.0 * std::numbers::pi * (rate / 4.0) * t + std::numbers::pi / 4.0);
                break;
            case Kind::transients:
            {
                const double sinceHit = std::fmod (t, 0.25);
                const double env = std::exp (-sinceHit * 40.0);
                l = env * noiseL.nextWhite();
                r = env * noiseR.nextWhite();
                break;
            }
            case Kind::pink:
                l = 4.0 * noiseL.nextSample();
                r = 4.0 * noiseR.nextSample();
                break;
        }
        s.left[i] = static_cast<float> (l);
        s.right[i] = static_cast<float> (r);
    }
    return s;
}

TruePeakLimiter makeLimiter (double rate, TruePeakLimiter::Settings settings)
{
    TruePeakLimiter limiter;
    limiter.setSettings (settings);
    limiter.prepare (rate, 2);
    return limiter;
}

void processInBlocks (TruePeakLimiter& limiter, Stereo& s, int blockSize)
{
    const auto total = static_cast<int> (s.left.size());
    for (int start = 0; start < total; start += blockSize)
    {
        const auto n = std::min (blockSize, total - start);
        float* channels[] = { s.left.data() + start, s.right.data() + start };
        limiter.process (channels, n);
    }
}
}

TEST_CASE ("Limiter output never exceeds the ceiling", "[dsp][limiter]")
{
    const auto rate = GENERATE (44100.0, 48000.0, 96000.0);
    const auto kind = GENERATE (Kind::sine, Kind::square, Kind::interSample, Kind::transients, Kind::pink);
    const auto ceiling = GENERATE (-1.0, -0.3);
    INFO (name (kind) << " at " << rate << " Hz, ceiling " << ceiling << " dBTP");

    auto signal = makeSignal (kind, rate, 3.0);
    auto limiter = makeLimiter (rate, { 12.0, ceiling, 50.0 });
    processInBlocks (limiter, signal, 512);

    const mw::dsp::ReferenceTruePeak reference;
    const float* channels[] = { signal.left.data(), signal.right.data() };
    const auto measured = reference.peakDbtp (channels, 2, static_cast<int> (signal.left.size()));
    INFO ("measured " << measured << " dBTP");
    CHECK (measured <= ceiling);
    CHECK (measured > ceiling - 1.0);
}

TEST_CASE ("Limiter below the ceiling is a pure delay", "[dsp][limiter]")
{
    const double rate = 48000.0;
    auto signal = makeSignal (Kind::pink, rate, 1.0);
    for (auto* channel : { &signal.left, &signal.right })
        for (auto& v : *channel)
            v *= 0.05f;
    const auto original = signal;

    auto limiter = makeLimiter (rate, { 0.0, -1.0, 100.0 });
    processInBlocks (limiter, signal, 333);

    const auto d = static_cast<size_t> (limiter.latencySamples());
    for (size_t i = d; i < signal.left.size(); ++i)
    {
        REQUIRE (std::bit_cast<std::uint32_t> (signal.left[i]) == std::bit_cast<std::uint32_t> (original.left[i - d]));
        REQUIRE (std::bit_cast<std::uint32_t> (signal.right[i]) == std::bit_cast<std::uint32_t> (original.right[i - d]));
    }
}

TEST_CASE ("Impulse comes out after exactly the reported latency", "[dsp][limiter]")
{
    const auto rate = GENERATE (44100.0, 48000.0, 96000.0);
    auto limiter = makeLimiter (rate, {});
    const auto d = limiter.latencySamples();
    CHECK (d == static_cast<int> (std::lround (rate * TruePeakLimiter::lookaheadMs / 1000.0)) - 1 + TruePeakLimiter::detectorSpan);

    Stereo s { std::vector<float> (static_cast<size_t> (d + 100), 0.0f), std::vector<float> (static_cast<size_t> (d + 100), 0.0f) };
    s.left[0] = 0.25f;
    processInBlocks (limiter, s, 64);

    for (size_t i = 0; i < s.left.size(); ++i)
    {
        if (static_cast<int> (i) == d)
            CHECK (s.left[i] == Catch::Approx (0.25f));
        else
            CHECK (std::fpclassify (s.left[i]) == FP_ZERO);
    }
}

TEST_CASE ("Bypassed limiter keeps the same delay", "[dsp][limiter]")
{
    TruePeakLimiter limiter;
    limiter.setSettings ({ 12.0, -1.0, 100.0 });
    limiter.setBypassed (true);
    limiter.prepare (48000.0, 2);

    auto signal = makeSignal (Kind::sine, 48000.0, 0.5);
    const auto original = signal;
    processInBlocks (limiter, signal, 512);

    const auto d = static_cast<size_t> (limiter.latencySamples());
    for (size_t i = d; i < signal.left.size(); ++i)
        REQUIRE (std::bit_cast<std::uint32_t> (signal.left[i]) == std::bit_cast<std::uint32_t> (original.left[i - d]));
}

TEST_CASE ("Gain recovers at the release rate", "[dsp][limiter]")
{
    const double rate = 48000.0;
    const double releaseMs = 200.0;
    auto limiter = makeLimiter (rate, { 0.0, -1.0, releaseMs });

    auto loud = makeSignal (Kind::sine, rate, 0.5);
    Stereo quiet { std::vector<float> (static_cast<size_t> (rate), 0.0f), std::vector<float> (static_cast<size_t> (rate), 0.0f) };
    for (size_t i = 0; i < quiet.left.size(); ++i)
        quiet.left[i] = quiet.right[i] = static_cast<float> (0.1 * std::sin (2.0 * std::numbers::pi * 1000.0 * static_cast<double> (i) / rate));

    processInBlocks (limiter, loud, 512);
    const double reduced = std::pow (10.0, limiter.gainReductionDb() / 20.0);
    REQUIRE (limiter.gainReductionDb() < -0.5);

    std::vector<double> trace;
    for (size_t i = 0; i < quiet.left.size(); ++i)
    {
        float* channels[] = { quiet.left.data() + i, quiet.right.data() + i };
        limiter.process (channels, 1);
        trace.push_back (std::pow (10.0, limiter.gainReductionDb() / 20.0));
    }

    const double goal = reduced + (1.0 - reduced) * (1.0 - std::exp (-1.0));
    double reachedMs = -1.0;
    for (size_t i = 0; i < trace.size(); ++i)
    {
        if (trace[i] >= goal)
        {
            reachedMs = static_cast<double> (i) / rate * 1000.0;
            break;
        }
    }
    const double holdMs = (limiter.latencySamples() + 1) / rate * 1000.0;
    INFO ("63% recovery after " << reachedMs << " ms (hold " << holdMs << " ms)");
    CHECK (reachedMs - holdMs == Catch::Approx (releaseMs).epsilon (0.15));
    CHECK (limiter.gainReductionDb() == Catch::Approx (0.0).margin (0.01));
}

TEST_CASE ("Limiter settings are clamped to safe ranges", "[dsp][limiter]")
{
    const auto c = TruePeakLimiter::clamp ({ 40.0, 3.0, 0.0 });
    CHECK (c.driveDb == Catch::Approx (24.0));
    CHECK (c.ceilingDb == Catch::Approx (0.0));
    CHECK (c.releaseMs == Catch::Approx (1.0));
}
