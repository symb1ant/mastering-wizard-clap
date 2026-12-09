// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <array>

namespace mw::dsp
{
class ReferenceTruePeak
{
public:
    static constexpr int oversampling = 16;
    static constexpr int halfTaps = 16;

    ReferenceTruePeak();

    double peak (const float* samples, int numSamples) const;
    double peakDbtp (const float* const* channels, int numChannels, int numSamples) const;

private:
    std::array<std::array<double, 2 * halfTaps>, oversampling> kernel {};
};
}
