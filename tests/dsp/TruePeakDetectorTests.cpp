// SPDX-License-Identifier: AGPL-3.0-or-later
#include "dsp/TruePeakDetector.h"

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

double toDb (float x)
{
    return 20.0 * std::log10 (static_cast<double> (x));
}
}

TEST_CASE ("Low frequency sine true peak matches amplitude", "[dsp][truepeak]")
{
    mw::dsp::TruePeakDetector detector;
    const auto signal = sine (997.0, 48000.0, 0.5, 0.0, 48000);
    detector.process (signal.data(), static_cast<int> (signal.size()));
    CHECK (toDb (detector.peak()) == Catch::Approx (-6.02).margin (0.1));
}

TEST_CASE ("Inter-sample peak at fs/4 is recovered", "[dsp][truepeak]")
{
    mw::dsp::TruePeakDetector detector;
    const auto signal = sine (12000.0, 48000.0, 1.0, std::numbers::pi / 4.0, 4800);

    float samplePeak = 0.0f;
    for (auto s : signal)
        samplePeak = std::max (samplePeak, std::abs (s));
    REQUIRE (toDb (samplePeak) == Catch::Approx (-3.01).margin (0.05));

    detector.process (signal.data(), static_cast<int> (signal.size()));
    CHECK (toDb (detector.peak()) == Catch::Approx (0.0).margin (0.2));
}

TEST_CASE ("True peak is never below sample peak", "[dsp][truepeak]")
{
    mw::dsp::TruePeakDetector detector;
    std::vector<float> impulse (100, 0.0f);
    impulse[50] = 0.8f;
    detector.process (impulse.data(), static_cast<int> (impulse.size()));
    CHECK (detector.peak() >= 0.8f);
}

TEST_CASE ("Reset clears the held peak", "[dsp][truepeak]")
{
    mw::dsp::TruePeakDetector detector;
    const auto signal = sine (1000.0, 48000.0, 0.9, 0.0, 4800);
    detector.process (signal.data(), static_cast<int> (signal.size()));
    REQUIRE (detector.peak() > 0.8f);
    detector.reset();
    CHECK (detector.peak() < 1.0e-9f);
}
