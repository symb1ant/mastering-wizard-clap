// SPDX-License-Identifier: AGPL-3.0-or-later
#include "dsp/MasteringChain.h"
#include "dsp/PinkNoise.h"
#include "dsp/ReferenceTruePeak.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <bit>
#include <cmath>
#include <cstdint>
#include <vector>

using mw::dsp::MasteringChain;

namespace
{
struct Stereo
{
    std::vector<float> left;
    std::vector<float> right;
};

Stereo pink (double seconds, float scale)
{
    const auto count = static_cast<size_t> (seconds * 48000.0);
    Stereo s { std::vector<float> (count), std::vector<float> (count) };
    mw::dsp::PinkNoise l (1), r (2);
    for (size_t i = 0; i < count; ++i)
    {
        s.left[i] = scale * l.nextSample();
        s.right[i] = scale * r.nextSample();
    }
    return s;
}

void run (MasteringChain& chain, Stereo& s)
{
    float* channels[] = { s.left.data(), s.right.data() };
    chain.process (channels, static_cast<int> (s.left.size()));
}
}

TEST_CASE ("Default chain is a bit-exact delay", "[dsp][chain]")
{
    MasteringChain chain;
    chain.prepare (48000.0, 2);
    auto s = pink (1.0, 0.5f);
    const auto original = s;
    run (chain, s);

    const auto d = static_cast<size_t> (chain.latencySamples());
    REQUIRE (d > 0);
    for (size_t i = d; i < s.left.size(); ++i)
        REQUIRE (std::bit_cast<std::uint32_t> (s.left[i]) == std::bit_cast<std::uint32_t> (original.left[i - d]));
}

TEST_CASE ("Output gain is applied after the limiter and clamped to 0 dB", "[dsp][chain]")
{
    MasteringChain::Settings settings;
    settings.outputGainDb = -6.0;
    MasteringChain chain;
    chain.setSettings (settings);
    chain.prepare (48000.0, 2);

    Stereo ones { std::vector<float> (4800, 1.0f), std::vector<float> (4800, 1.0f) };
    run (chain, ones);
    CHECK (ones.left.back() == Catch::Approx (std::pow (10.0, -6.0 / 20.0)).epsilon (1.0e-6));

    settings.outputGainDb = 6.0;
    chain.setSettings (settings);
    Stereo more { std::vector<float> (4800, 0.5f), std::vector<float> (4800, 0.5f) };
    run (chain, more);
    CHECK (more.left.back() == Catch::Approx (0.5f).epsilon (1.0e-6));
}

TEST_CASE ("Full chain stays under the limiter ceiling", "[dsp][chain]")
{
    MasteringChain::Settings settings;
    settings.eq[mw::dsp::Equaliser::lowShelf].gainDb = 3.0;
    settings.compressorBypass = false;
    settings.compressor.thresholdDb = -24.0;
    settings.limiterBypass = false;
    settings.limiter = { 12.0, -1.0, 100.0 };

    MasteringChain chain;
    chain.setSettings (settings);
    chain.prepare (48000.0, 2);
    auto s = pink (5.0, 2.0f);
    run (chain, s);

    const mw::dsp::ReferenceTruePeak reference;
    const float* channels[] = { s.left.data(), s.right.data() };
    CHECK (reference.peakDbtp (channels, 2, static_cast<int> (s.left.size())) <= -1.0);
}
