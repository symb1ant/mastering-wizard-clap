// SPDX-License-Identifier: AGPL-3.0-or-later
#include "dsp/PinkNoise.h"

#include <juce_dsp/juce_dsp.h>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <vector>

TEST_CASE ("Pink noise is deterministic for a given seed", "[dsp][pink]")
{
    mw::dsp::PinkNoise a (7);
    mw::dsp::PinkNoise b (7);
    mw::dsp::PinkNoise c (8);
    bool anyDifferent = false;
    for (int i = 0; i < 1000; ++i)
    {
        const auto x = a.nextSample();
        REQUIRE (juce::exactlyEqual (x, b.nextSample()));
        anyDifferent = anyDifferent || ! juce::exactlyEqual (x, c.nextSample());
    }
    CHECK (anyDifferent);
}

TEST_CASE ("White source is uniform in [-1, 1)", "[dsp][pink]")
{
    mw::dsp::PinkNoise noise (3);
    double sum = 0.0;
    constexpr int count = 200000;
    for (int i = 0; i < count; ++i)
    {
        const auto w = noise.nextWhite();
        REQUIRE (w >= -1.0f);
        REQUIRE (w < 1.0f);
        sum += w;
    }
    CHECK (sum / count == Catch::Approx (0.0).margin (0.01));
}

TEST_CASE ("Pink noise has equal energy per octave", "[dsp][pink]")
{
    constexpr int order = 13;
    constexpr int fftSize = 1 << order;
    constexpr int frames = 256;
    constexpr double sampleRate = 48000.0;

    juce::dsp::FFT fft (order);
    juce::dsp::WindowingFunction<float> window (fftSize, juce::dsp::WindowingFunction<float>::hann, false);
    std::vector<float> data (2 * fftSize);
    std::vector<double> spectrum (fftSize / 2 + 1, 0.0);

    mw::dsp::PinkNoise noise (11);
    for (int i = 0; i < 48000; ++i)
        noise.nextSample();

    for (int f = 0; f < frames; ++f)
    {
        std::fill (data.begin(), data.end(), 0.0f);
        for (int i = 0; i < fftSize; ++i)
            data[static_cast<size_t> (i)] = noise.nextSample();
        window.multiplyWithWindowingTable (data.data(), fftSize);
        fft.performFrequencyOnlyForwardTransform (data.data(), true);
        for (size_t k = 0; k < spectrum.size(); ++k)
            spectrum[k] += static_cast<double> (data[k]) * data[k];
    }

    auto bandEnergyDb = [&] (double lo, double hi)
    {
        const auto binLo = static_cast<size_t> (std::ceil (lo * fftSize / sampleRate));
        const auto binHi = static_cast<size_t> (std::floor (hi * fftSize / sampleRate));
        double sum = 0.0;
        for (auto k = binLo; k < binHi; ++k)
            sum += spectrum[k];
        return 10.0 * std::log10 (sum);
    };

    const double reference = bandEnergyDb (800.0, 1600.0);
    for (double lo = 50.0; lo < 12800.0; lo *= 2.0)
    {
        INFO ("octave starting at " << lo << " Hz");
        CHECK (bandEnergyDb (lo, 2.0 * lo) == Catch::Approx (reference).margin (1.0));
    }
}

TEST_CASE ("Pink noise output stays bounded", "[dsp][pink]")
{
    mw::dsp::PinkNoise noise (5);
    float peak = 0.0f;
    for (int i = 0; i < 480000; ++i)
        peak = std::max (peak, std::abs (noise.nextSample()));
    CHECK (peak < 1.0f);
    CHECK (peak > 0.1f);
}
