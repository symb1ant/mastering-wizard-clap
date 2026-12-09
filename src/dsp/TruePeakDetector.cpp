// SPDX-License-Identifier: AGPL-3.0-or-later
#include "dsp/TruePeakDetector.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace mw::dsp
{
namespace
{
double besselI0 (double x)
{
    double sum = 1.0;
    double term = 1.0;
    const double halfX = x * 0.5;
    for (int k = 1; k < 50; ++k)
    {
        term *= (halfX / k) * (halfX / k);
        sum += term;
        if (term < sum * 1.0e-12)
            break;
    }
    return sum;
}
}

TruePeakDetector::TruePeakDetector()
{
    constexpr double cutoff = 0.115;
    constexpr double beta = 7.0;
    const double centre = (numTaps - 1) * 0.5;
    const double i0Beta = besselI0 (beta);

    std::array<double, numTaps> h {};
    double sum = 0.0;
    for (int n = 0; n < numTaps; ++n)
    {
        const double t = n - centre;
        const double arg = 2.0 * cutoff * t;
        const double sinc = std::abs (arg) < 1.0e-12 ? 1.0 : std::sin (std::numbers::pi * arg) / (std::numbers::pi * arg);
        const double r = t / centre;
        const double window = besselI0 (beta * std::sqrt (std::max (0.0, 1.0 - r * r))) / i0Beta;
        h[static_cast<size_t> (n)] = 2.0 * cutoff * sinc * window;
        sum += h[static_cast<size_t> (n)];
    }

    for (int n = 0; n < numTaps; ++n)
        coeffs[static_cast<size_t> (n)] = static_cast<float> (h[static_cast<size_t> (n)] * oversampling / sum);
}

void TruePeakDetector::reset() noexcept
{
    history.fill (0.0f);
    writePos = 0;
    maxAbs = 0.0f;
}

float TruePeakDetector::processSample (float x) noexcept
{
    writePos = (writePos == 0) ? tapsPerPhase - 1 : writePos - 1;
    history[static_cast<size_t> (writePos)] = x;
    history[static_cast<size_t> (writePos + tapsPerPhase)] = x;

    const float* recent = history.data() + writePos;
    float blockPeak = std::abs (x);
    for (int phase = 0; phase < oversampling; ++phase)
    {
        float y = 0.0f;
        for (int k = 0; k < tapsPerPhase; ++k)
            y += coeffs[static_cast<size_t> (phase + oversampling * k)] * recent[k];
        blockPeak = std::max (blockPeak, std::abs (y));
    }

    maxAbs = std::max (maxAbs, blockPeak);
    return blockPeak;
}

void TruePeakDetector::process (const float* samples, int numSamples) noexcept
{
    for (int i = 0; i < numSamples; ++i)
        processSample (samples[i]);
}
}
