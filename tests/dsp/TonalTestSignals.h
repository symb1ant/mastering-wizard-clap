// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "dsp/PinkNoise.h"
#include "dsp/SpectrumAccumulator.h"
#include "dsp/TonalBalance.h"

#include <cmath>
#include <numbers>
#include <vector>

namespace mw::test
{
enum class Colour
{
    pink,
    white,
    brown,
    pinkHighShelf
};

constexpr double brownCornerHz = 5.0;
constexpr double shelfFrequencyHz = 2000.0;
constexpr double shelfGainDb = 6.0;

struct HighShelf
{
    double b0, b1, b2, a1, a2;
    double z1 = 0.0, z2 = 0.0;

    HighShelf (double sampleRate, double frequency, double gainDb)
    {
        const double a = std::pow (10.0, gainDb / 40.0);
        const double w0 = 2.0 * std::numbers::pi * frequency / sampleRate;
        const double cosw = std::cos (w0);
        const double alpha = std::sin (w0) / 2.0 * std::sqrt (2.0);
        const double sq = 2.0 * std::sqrt (a) * alpha;
        const double a0 = (a + 1.0) - (a - 1.0) * cosw + sq;
        b0 = a * ((a + 1.0) + (a - 1.0) * cosw + sq) / a0;
        b1 = -2.0 * a * ((a - 1.0) + (a + 1.0) * cosw) / a0;
        b2 = a * ((a + 1.0) + (a - 1.0) * cosw - sq) / a0;
        a1 = 2.0 * ((a - 1.0) - (a + 1.0) * cosw) / a0;
        a2 = ((a + 1.0) - (a - 1.0) * cosw - sq) / a0;
    }

    double process (double x)
    {
        const double y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }
};

inline std::vector<float> colouredNoise (Colour colour, double sampleRate, double seconds, std::uint64_t seed)
{
    const auto count = static_cast<size_t> (seconds * sampleRate);
    std::vector<float> out (count);
    mw::dsp::PinkNoise noise (seed);
    HighShelf shelf (sampleRate, shelfFrequencyHz, shelfGainDb);
    const double leak = std::exp (-2.0 * std::numbers::pi * brownCornerHz / sampleRate);
    double brown = 0.0;

    for (size_t i = 0; i < count; ++i)
    {
        double s = 0.0;
        switch (colour)
        {
            case Colour::pink: s = noise.nextSample(); break;
            case Colour::white: s = 0.3 * noise.nextWhite(); break;
            case Colour::brown:
                brown = leak * brown + noise.nextWhite();
                s = brown * 0.01;
                break;
            case Colour::pinkHighShelf: s = 0.5 * shelf.process (noise.nextSample()); break;
        }
        out[i] = static_cast<float> (s);
    }
    return out;
}

inline mw::dsp::tonal::BandValues measureLevels (Colour colour, double sampleRate, double seconds = 60.0)
{
    const auto left = colouredNoise (colour, sampleRate, seconds, 21);
    const auto right = colouredNoise (colour, sampleRate, seconds, 22);
    mw::dsp::SpectrumAccumulator accumulator;
    accumulator.prepare (sampleRate);
    accumulator.push (left.data(), right.data(), static_cast<int> (left.size()));
    return mw::dsp::tonal::levelsFromEnergies (accumulator.bandEnergies()).value();
}

inline mw::dsp::tonal::BandValues expectedLevels (Colour colour)
{
    using namespace mw::dsp::tonal;
    BandValues energies {};
    for (size_t b = 0; b < numBands; ++b)
    {
        const auto lo = bands[b].low;
        const auto hi = bands[b].high;
        switch (colour)
        {
            case Colour::pink: energies[b] = std::log (hi / lo); break;
            case Colour::white: energies[b] = hi - lo; break;
            case Colour::brown: energies[b] = (std::atan (hi / brownCornerHz) - std::atan (lo / brownCornerHz)) / brownCornerHz; break;
            case Colour::pinkHighShelf: energies[b] = std::log (hi / lo); break;
        }
    }
    return levelsFromEnergies (energies).value();
}
}
