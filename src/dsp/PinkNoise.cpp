// SPDX-License-Identifier: AGPL-3.0-or-later
#include "dsp/PinkNoise.h"

namespace mw::dsp
{
PinkNoise::PinkNoise (std::uint64_t seed) noexcept
    : state (seed == 0 ? 0x9E3779B97F4A7C15ull : seed)
{
}

float PinkNoise::nextWhite() noexcept
{
    state ^= state >> 12;
    state ^= state << 25;
    state ^= state >> 27;
    const auto bits = (state * 0x2545F4914F6CDD1Dull) >> 40;
    return static_cast<float> (static_cast<double> (bits) / static_cast<double> (1ull << 23) - 1.0);
}

float PinkNoise::nextSample() noexcept
{
    const double white = nextWhite();
    b0 = 0.99886 * b0 + white * 0.0555179;
    b1 = 0.99332 * b1 + white * 0.0750759;
    b2 = 0.96900 * b2 + white * 0.1538520;
    b3 = 0.86650 * b3 + white * 0.3104856;
    b4 = 0.55000 * b4 + white * 0.5329522;
    b5 = -0.7616 * b5 - white * 0.0168980;
    const double pink = b0 + b1 + b2 + b3 + b4 + b5 + b6 + white * 0.5362;
    b6 = white * 0.115926;
    return static_cast<float> (pink * 0.11);
}
}
