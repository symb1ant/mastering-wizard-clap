// SPDX-License-Identifier: AGPL-3.0-or-later
#include "dsp/ReferenceTruePeak.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>

namespace mw::dsp
{
namespace
{
constexpr double kaiserBeta = 10.0;
constexpr double candidateFraction = 0.5;

double besselI0 (double x)
{
    double sum = 1.0;
    double term = 1.0;
    for (int k = 1; k < 60; ++k)
    {
        term *= (x / (2.0 * k)) * (x / (2.0 * k));
        sum += term;
        if (term < sum * 1.0e-14)
            break;
    }
    return sum;
}
}

ReferenceTruePeak::ReferenceTruePeak()
{
    const double i0Beta = besselI0 (kaiserBeta);
    for (int phase = 0; phase < oversampling; ++phase)
    {
        const double fraction = static_cast<double> (phase) / oversampling;
        for (int k = 0; k < 2 * halfTaps; ++k)
        {
            const double t = (k - halfTaps + 1) - fraction;
            const double sinc = std::abs (t) < 1.0e-12 ? 1.0 : std::sin (std::numbers::pi * t) / (std::numbers::pi * t);
            const double r = t / halfTaps;
            const double window = std::abs (r) >= 1.0 ? 0.0 : besselI0 (kaiserBeta * std::sqrt (1.0 - r * r)) / i0Beta;
            kernel[static_cast<size_t> (phase)][static_cast<size_t> (k)] = sinc * window;
        }
    }
}

double ReferenceTruePeak::peak (const float* x, int n) const
{
    double samplePeak = 0.0;
    for (int i = 0; i < n; ++i)
        samplePeak = std::max (samplePeak, static_cast<double> (std::abs (x[i])));

    double best = samplePeak;
    const double threshold = samplePeak * candidateFraction;
    for (int i = halfTaps - 1; i + halfTaps < n; ++i)
    {
        if (std::max (std::abs (x[i]), std::abs (x[i + 1])) < threshold)
            continue;

        for (int phase = 1; phase < oversampling; ++phase)
        {
            const auto& taps = kernel[static_cast<size_t> (phase)];
            const float* window = x + i - halfTaps + 1;
            double y = 0.0;
            for (int k = 0; k < 2 * halfTaps; ++k)
                y += taps[static_cast<size_t> (k)] * window[k];
            best = std::max (best, std::abs (y));
        }
    }
    return best;
}

double ReferenceTruePeak::peakDbtp (const float* const* channels, int numChannels, int numSamples) const
{
    double best = 0.0;
    for (int ch = 0; ch < numChannels; ++ch)
        best = std::max (best, peak (channels[ch], numSamples));
    return best > 0.0 ? 20.0 * std::log10 (best) : -std::numeric_limits<double>::infinity();
}
}
