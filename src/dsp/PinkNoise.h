// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <cstdint>

namespace mw::dsp
{
class PinkNoise
{
public:
    explicit PinkNoise (std::uint64_t seed = 1) noexcept;

    float nextSample() noexcept;
    float nextWhite() noexcept;

private:
    std::uint64_t state;
    double b0 = 0.0, b1 = 0.0, b2 = 0.0, b3 = 0.0, b4 = 0.0, b5 = 0.0, b6 = 0.0;
};
}
