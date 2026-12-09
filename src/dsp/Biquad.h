// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <algorithm>
#include <cmath>
#include <complex>
#include <numbers>

namespace mw::dsp
{
struct BiquadCoefficients
{
    double b0 = 1.0, b1 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0;

    static BiquadCoefficients identity() noexcept { return {}; }

    static BiquadCoefficients peaking (double sampleRate, double frequency, double gainDb, double q) noexcept
    {
        const auto [a, w0, alpha] = prewarp (sampleRate, frequency, gainDb, q);
        const double cosw = std::cos (w0);
        const double a0 = 1.0 + alpha / a;
        return normalise (1.0 + alpha * a, -2.0 * cosw, 1.0 - alpha * a, a0, -2.0 * cosw, 1.0 - alpha / a);
    }

    static BiquadCoefficients lowShelf (double sampleRate, double frequency, double gainDb, double q) noexcept
    {
        const auto [a, w0, alpha] = prewarp (sampleRate, frequency, gainDb, q);
        const double cosw = std::cos (w0);
        const double sq = 2.0 * std::sqrt (a) * alpha;
        return normalise (a * ((a + 1.0) - (a - 1.0) * cosw + sq),
                          2.0 * a * ((a - 1.0) - (a + 1.0) * cosw),
                          a * ((a + 1.0) - (a - 1.0) * cosw - sq),
                          (a + 1.0) + (a - 1.0) * cosw + sq,
                          -2.0 * ((a - 1.0) + (a + 1.0) * cosw),
                          (a + 1.0) + (a - 1.0) * cosw - sq);
    }

    static BiquadCoefficients highShelf (double sampleRate, double frequency, double gainDb, double q) noexcept
    {
        const auto [a, w0, alpha] = prewarp (sampleRate, frequency, gainDb, q);
        const double cosw = std::cos (w0);
        const double sq = 2.0 * std::sqrt (a) * alpha;
        return normalise (a * ((a + 1.0) + (a - 1.0) * cosw + sq),
                          -2.0 * a * ((a - 1.0) + (a + 1.0) * cosw),
                          a * ((a + 1.0) + (a - 1.0) * cosw - sq),
                          (a + 1.0) - (a - 1.0) * cosw + sq,
                          2.0 * ((a - 1.0) - (a + 1.0) * cosw),
                          (a + 1.0) - (a - 1.0) * cosw - sq);
    }

    static BiquadCoefficients highPass (double sampleRate, double frequency, double q = std::numbers::sqrt2 / 2.0) noexcept
    {
        const auto [a, w0, alpha] = prewarp (sampleRate, frequency, 0.0, q);
        const double cosw = std::cos (w0);
        return normalise ((1.0 + cosw) / 2.0, -(1.0 + cosw), (1.0 + cosw) / 2.0, 1.0 + alpha, -2.0 * cosw, 1.0 - alpha);
    }

    double magnitudeDb (double sampleRate, double frequency) const noexcept
    {
        const auto z1 = std::polar (1.0, -2.0 * std::numbers::pi * frequency / sampleRate);
        const auto z2 = z1 * z1;
        const auto h = (b0 + b1 * z1 + b2 * z2) / (1.0 + a1 * z1 + a2 * z2);
        return 20.0 * std::log10 (std::abs (h));
    }

private:
    struct Prewarped
    {
        double a, w0, alpha;
    };

    static Prewarped prewarp (double sampleRate, double frequency, double gainDb, double q) noexcept
    {
        const double f = std::clamp (frequency, 1.0, sampleRate * 0.49);
        const double w0 = 2.0 * std::numbers::pi * f / sampleRate;
        return { std::pow (10.0, gainDb / 40.0), w0, std::sin (w0) / (2.0 * std::max (q, 0.01)) };
    }

    static BiquadCoefficients normalise (double b0, double b1, double b2, double a0, double a1, double a2) noexcept
    {
        return { b0 / a0, b1 / a0, b2 / a0, a1 / a0, a2 / a0 };
    }
};

struct BiquadState
{
    double z1 = 0.0, z2 = 0.0;

    double process (const BiquadCoefficients& c, double x) noexcept
    {
        const double y = c.b0 * x + z1;
        z1 = c.b1 * x - c.a1 * y + z2;
        z2 = c.b2 * x - c.a2 * y;
        return y;
    }

    void reset() noexcept { z1 = z2 = 0.0; }
};
}
