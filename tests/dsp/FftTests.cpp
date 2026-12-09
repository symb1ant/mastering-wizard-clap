// SPDX-License-Identifier: AGPL-3.0-or-later
#include "dsp/Fft.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <numbers>
#include <random>
#include <vector>

namespace
{
std::vector<std::complex<double>> randomSignal (int n, unsigned seed)
{
    std::mt19937 rng (seed);
    std::uniform_real_distribution<double> dist (-1.0, 1.0);
    std::vector<std::complex<double>> data (static_cast<size_t> (n));
    for (auto& x : data)
        x = { dist (rng), dist (rng) };
    return data;
}
}

TEST_CASE ("FFT matches a naive DFT", "[dsp][fft]")
{
    constexpr int order = 6;
    constexpr int n = 1 << order;
    const auto input = randomSignal (n, 1);

    auto fast = input;
    mw::dsp::Fft (order).forward (fast.data());

    for (int k = 0; k < n; ++k)
    {
        std::complex<double> expected {};
        for (int t = 0; t < n; ++t)
            expected += input[static_cast<size_t> (t)] * std::polar (1.0, -2.0 * std::numbers::pi * k * t / n);
        CHECK (fast[static_cast<size_t> (k)].real() == Catch::Approx (expected.real()).margin (1.0e-9));
        CHECK (fast[static_cast<size_t> (k)].imag() == Catch::Approx (expected.imag()).margin (1.0e-9));
    }
}

TEST_CASE ("FFT satisfies Parseval's theorem", "[dsp][fft]")
{
    constexpr int order = 13;
    constexpr int n = 1 << order;
    auto data = randomSignal (n, 2);

    double timeEnergy = 0.0;
    for (const auto& x : data)
        timeEnergy += std::norm (x);

    mw::dsp::Fft (order).forward (data.data());
    double freqEnergy = 0.0;
    for (const auto& x : data)
        freqEnergy += std::norm (x);

    CHECK (freqEnergy / n == Catch::Approx (timeEnergy).epsilon (1.0e-10));
}

TEST_CASE ("FFT puts a bin-centred sine in one bin", "[dsp][fft]")
{
    constexpr int order = 10;
    constexpr int n = 1 << order;
    constexpr int bin = 37;
    std::vector<std::complex<double>> data (n);
    for (int t = 0; t < n; ++t)
        data[static_cast<size_t> (t)] = { std::cos (2.0 * std::numbers::pi * bin * t / n), 0.0 };

    mw::dsp::Fft (order).forward (data.data());
    CHECK (std::abs (data[bin]) == Catch::Approx (n / 2.0));
    CHECK (std::abs (data[n - bin]) == Catch::Approx (n / 2.0));
    CHECK (std::abs (data[bin + 1]) == Catch::Approx (0.0).margin (1.0e-9));
}
