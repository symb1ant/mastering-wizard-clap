// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <array>

namespace mw::dsp
{
class TruePeakDetector
{
public:
    static constexpr int oversampling = 4;
    static constexpr int tapsPerPhase = 24;
    static constexpr int numTaps = oversampling * tapsPerPhase;

    TruePeakDetector();

    void reset() noexcept;
    float processSample (float x) noexcept;
    void process (const float* samples, int numSamples) noexcept;
    float peak() const noexcept { return maxAbs; }

private:
    std::array<float, numTaps> coeffs {};
    std::array<float, 2 * tapsPerPhase> history {};
    int writePos = 0;
    float maxAbs = 0.0f;
};
}
