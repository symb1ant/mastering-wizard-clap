// SPDX-License-Identifier: AGPL-3.0-or-later
#include "dsp/Equaliser.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <bit>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <vector>

using mw::dsp::BiquadCoefficients;
using mw::dsp::Equaliser;

namespace
{
constexpr double rate = 48000.0;

Equaliser makeEq (const std::array<Equaliser::BandSettings, Equaliser::numBands>& settings)
{
    Equaliser eq;
    for (int b = 0; b < Equaliser::numBands; ++b)
        eq.setBand (b, settings[static_cast<size_t> (b)]);
    eq.prepare (rate, 2);
    return eq;
}

std::array<Equaliser::BandSettings, Equaliser::numBands> flatBands()
{
    return { { { 100.0, 0.0, Equaliser::shelfQ }, { 400.0, 0.0, 1.0 }, { 3000.0, 0.0, 1.0 }, { 8000.0, 0.0, Equaliser::shelfQ } } };
}

double measureSineGainDb (Equaliser& eq, double frequency)
{
    const int count = static_cast<int> (rate);
    std::vector<float> left (static_cast<size_t> (count)), right (static_cast<size_t> (count));
    for (int i = 0; i < count; ++i)
        left[static_cast<size_t> (i)] = right[static_cast<size_t> (i)] = static_cast<float> (0.25 * std::sin (2.0 * std::numbers::pi * frequency * i / rate));

    float* channels[] = { left.data(), right.data() };
    eq.process (channels, count);

    double sumSquares = 0.0;
    for (int i = count / 2; i < count; ++i)
        sumSquares += static_cast<double> (left[static_cast<size_t> (i)]) * left[static_cast<size_t> (i)];
    const double rms = std::sqrt (sumSquares / (count - count / 2));
    return 20.0 * std::log10 (rms / (0.25 / std::numbers::sqrt2));
}
}

TEST_CASE ("Bell gives its gain at the centre frequency", "[dsp][eq]")
{
    const auto gain = GENERATE (-12.0, -3.0, 4.5, 12.0);
    const auto c = BiquadCoefficients::peaking (rate, 1000.0, gain, 1.0);
    CHECK (c.magnitudeDb (rate, 1000.0) == Catch::Approx (gain).margin (0.01));
    CHECK (c.magnitudeDb (rate, 20.0) == Catch::Approx (0.0).margin (0.1));
    CHECK (c.magnitudeDb (rate, 20000.0) == Catch::Approx (0.0).margin (0.2));
}

TEST_CASE ("Shelves give full gain far away and half gain at the corner", "[dsp][eq]")
{
    const auto gain = GENERATE (-6.0, 6.0);
    const auto low = BiquadCoefficients::lowShelf (rate, 200.0, gain, Equaliser::shelfQ);
    CHECK (low.magnitudeDb (rate, 10.0) == Catch::Approx (gain).margin (0.1));
    CHECK (low.magnitudeDb (rate, 200.0) == Catch::Approx (gain / 2.0).margin (0.05));
    CHECK (low.magnitudeDb (rate, 10000.0) == Catch::Approx (0.0).margin (0.1));

    const auto high = BiquadCoefficients::highShelf (rate, 5000.0, gain, Equaliser::shelfQ);
    CHECK (high.magnitudeDb (rate, 20000.0) == Catch::Approx (gain).margin (0.2));
    CHECK (high.magnitudeDb (rate, 5000.0) == Catch::Approx (gain / 2.0).margin (0.05));
    CHECK (high.magnitudeDb (rate, 50.0) == Catch::Approx (0.0).margin (0.1));
}

TEST_CASE ("High-pass is -3 dB at the corner", "[dsp][eq]")
{
    const auto hp = BiquadCoefficients::highPass (rate, 100.0);
    CHECK (hp.magnitudeDb (rate, 100.0) == Catch::Approx (-3.01).margin (0.05));
    CHECK (hp.magnitudeDb (rate, 25.0) == Catch::Approx (-24.1).margin (0.3));
    CHECK (hp.magnitudeDb (rate, 5000.0) == Catch::Approx (0.0).margin (0.05));
}

TEST_CASE ("Measured sine gain matches the computed response", "[dsp][eq]")
{
    auto settings = flatBands();
    settings[Equaliser::lowShelf].gainDb = 4.0;
    settings[Equaliser::bell1].gainDb = -3.0;
    settings[Equaliser::bell2] = { 2500.0, 5.0, 2.0 };
    settings[Equaliser::highShelf].gainDb = -2.0;

    const auto frequency = GENERATE (50.0, 400.0, 1000.0, 2500.0, 12000.0);
    INFO (frequency << " Hz");
    auto eq = makeEq (settings);
    const auto expected = eq.magnitudeDb (frequency);
    CHECK (measureSineGainDb (eq, frequency) == Catch::Approx (expected).margin (0.1));
}

TEST_CASE ("Flat equaliser is bit-exact", "[dsp][eq]")
{
    auto eq = makeEq (flatBands());
    REQUIRE (eq.isPassingThrough());

    std::vector<float> left (1000), right (1000);
    for (size_t i = 0; i < left.size(); ++i)
    {
        left[i] = static_cast<float> (std::sin (0.01 * static_cast<double> (i)));
        right[i] = -left[i];
    }
    const auto original = left;
    float* channels[] = { left.data(), right.data() };
    eq.process (channels, 1000);

    for (size_t i = 0; i < left.size(); ++i)
        REQUIRE (std::bit_cast<std::uint32_t> (left[i]) == std::bit_cast<std::uint32_t> (original[i]));
}

TEST_CASE ("Gain changes ramp over 20 ms without steps", "[dsp][eq]")
{
    auto eq = makeEq (flatBands());
    auto boosted = flatBands();
    boosted[Equaliser::bell2] = { 1000.0, 12.0, 1.0 };
    for (int b = 0; b < Equaliser::numBands; ++b)
        eq.setBand (b, boosted[static_cast<size_t> (b)]);

    REQUIRE_FALSE (eq.isPassingThrough());

    const int count = static_cast<int> (rate * 0.05);
    std::vector<float> left (static_cast<size_t> (count)), right (static_cast<size_t> (count));
    for (int i = 0; i < count; ++i)
        left[static_cast<size_t> (i)] = right[static_cast<size_t> (i)] = static_cast<float> (0.1 * std::sin (2.0 * std::numbers::pi * 1000.0 * i / rate));
    const auto input = left;

    float* channels[] = { left.data(), right.data() };
    eq.process (channels, count);

    double maxEnvelopeStep = 0.0;
    const int period = 48;
    double previous = 0.1;
    for (int start = 0; start + period <= count; start += period)
    {
        double peak = 0.0;
        for (int i = start; i < start + period; ++i)
            peak = std::max (peak, static_cast<double> (std::abs (left[static_cast<size_t> (i)])));
        maxEnvelopeStep = std::max (maxEnvelopeStep, std::abs (20.0 * std::log10 (peak / previous)));
        previous = peak;
    }

    CHECK (maxEnvelopeStep < 1.5);
    CHECK (eq.magnitudeDb (1000.0) == Catch::Approx (12.0).margin (0.01));
}

TEST_CASE ("Bypass crossfades and then passes audio through untouched", "[dsp][eq]")
{
    auto settings = flatBands();
    settings[Equaliser::bell1].gainDb = 9.0;
    auto eq = makeEq (settings);
    eq.setBypassed (true);
    REQUIRE_FALSE (eq.isPassingThrough());

    std::vector<float> left (static_cast<size_t> (rate * 0.02), 0.1f), right = left;
    float* channels[] = { left.data(), right.data() };
    eq.process (channels, static_cast<int> (left.size()));
    CHECK (eq.isPassingThrough());

    std::vector<float> after (100, 0.3f), afterRight = after;
    float* afterChannels[] = { after.data(), afterRight.data() };
    eq.process (afterChannels, 100);
    for (auto v : after)
        CHECK (std::bit_cast<std::uint32_t> (v) == std::bit_cast<std::uint32_t> (0.3f));
}
