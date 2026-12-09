// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "dsp/TruePeakDetector.h"

#include <array>
#include <cstdint>
#include <limits>

namespace mw::dsp
{
class LoudnessMeter
{
public:
    static constexpr int maxChannels = 2;
    static constexpr double histogramFloorLufs = -70.0;
    static constexpr double histogramCeilingLufs = 10.0;
    static constexpr double histogramStepLu = 0.1;
    static constexpr int histogramBins = 800;

    struct Snapshot
    {
        double momentary = -std::numeric_limits<double>::infinity();
        double shortTerm = -std::numeric_limits<double>::infinity();
        double integrated = -std::numeric_limits<double>::infinity();
        double momentaryMax = -std::numeric_limits<double>::infinity();
        double shortTermMax = -std::numeric_limits<double>::infinity();
        double range = 0.0;
        double truePeak = -std::numeric_limits<double>::infinity();
        double seconds = 0.0;
    };

    void prepare (double sampleRate, int numChannels) noexcept;
    void reset() noexcept;
    void process (const float* const* channels, int numSamples) noexcept;

    double momentaryLufs() const noexcept { return momentary; }
    double shortTermLufs() const noexcept { return shortTerm; }
    double momentaryMaxLufs() const noexcept { return momentaryMax; }
    double shortTermMaxLufs() const noexcept { return shortTermMax; }
    double integratedLufs() const noexcept;
    double loudnessRangeLu() const noexcept;
    double truePeakDbtp() const noexcept;
    double measuredSeconds() const noexcept;
    Snapshot snapshot() const noexcept;

    static double powerToLufs (double meanPower) noexcept;

private:
    struct Biquad
    {
        double b0 = 1.0, b1 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0;
        double z1 = 0.0, z2 = 0.0;

        double process (double x) noexcept
        {
            const double y = b0 * x + z1;
            z1 = b1 * x - a1 * y + z2;
            z2 = b2 * x - a2 * y;
            return y;
        }
    };

    struct Histogram
    {
        std::array<std::uint64_t, histogramBins> counts {};
        std::array<double, histogramBins> powers {};

        void clear() noexcept;
        void add (double meanPower) noexcept;
        static double binCentreLufs (int bin) noexcept;
    };

    static constexpr int subHopsPerHop = 10;
    static constexpr int momentarySubHops = 40;
    static constexpr int shortTermSubHops = 300;

    void finishSubHop() noexcept;
    double windowPower (int subHops) const noexcept;

    double sampleRate = 48000.0;
    int numChannels = 0;
    std::array<int, subHopsPerHop + 1> subHopBounds {};
    int subHopIndex = 0;
    int subHopFill = 0;
    double subHopEnergy = 0.0;
    std::int64_t subHopsSeen = 0;
    std::int64_t samplesSeen = 0;

    std::array<double, shortTermSubHops> ringEnergy {};
    std::array<int, shortTermSubHops> ringSamples {};

    double momentary = 0.0;
    double shortTerm = 0.0;
    double momentaryMax = 0.0;
    double shortTermMax = 0.0;

    std::array<Biquad, maxChannels> shelf {};
    std::array<Biquad, maxChannels> highPass {};
    std::array<TruePeakDetector, maxChannels> truePeak {};

    Histogram gatingBlocks;
    Histogram shortTermBlocks;
};
}
