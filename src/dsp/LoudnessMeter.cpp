// SPDX-License-Identifier: AGPL-3.0-or-later
#include "dsp/LoudnessMeter.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>

namespace mw::dsp
{
namespace
{
constexpr double integratedRelativeGateLu = -10.0;
constexpr double rangeRelativeGateLu = -20.0;
constexpr double negativeInfinity = -std::numeric_limits<double>::infinity();
}

double LoudnessMeter::powerToLufs (double meanPower) noexcept
{
    return meanPower > 0.0 ? -0.691 + 10.0 * std::log10 (meanPower) : negativeInfinity;
}

void LoudnessMeter::Histogram::clear() noexcept
{
    counts.fill (0);
    powers.fill (0.0);
}

void LoudnessMeter::Histogram::add (double meanPower) noexcept
{
    const double lufs = powerToLufs (meanPower);
    if (! (lufs > histogramFloorLufs))
        return;
    const auto bin = std::min (histogramBins - 1, static_cast<int> ((lufs - histogramFloorLufs) / histogramStepLu));
    ++counts[static_cast<size_t> (bin)];
    powers[static_cast<size_t> (bin)] += meanPower;
}

double LoudnessMeter::Histogram::binCentreLufs (int bin) noexcept
{
    return histogramFloorLufs + (bin + 0.5) * histogramStepLu;
}

void LoudnessMeter::prepare (double newSampleRate, int channels) noexcept
{
    sampleRate = newSampleRate;
    numChannels = std::clamp (channels, 1, maxChannels);

    const auto hopSize = std::max (subHopsPerHop, static_cast<int> (std::lround (sampleRate * 0.1)));
    for (int j = 0; j <= subHopsPerHop; ++j)
        subHopBounds[static_cast<size_t> (j)] = static_cast<int> (std::lround (static_cast<double> (hopSize) * j / subHopsPerHop));

    {
        constexpr double f0 = 1681.974450955533;
        constexpr double gainDb = 3.999843853973347;
        constexpr double q = 0.7071752369554196;
        const double k = std::tan (std::numbers::pi * f0 / sampleRate);
        const double vh = std::pow (10.0, gainDb / 20.0);
        const double vb = std::pow (vh, 0.4996667741545416);
        const double a0 = 1.0 + k / q + k * k;

        Biquad s;
        s.b0 = (vh + vb * k / q + k * k) / a0;
        s.b1 = 2.0 * (k * k - vh) / a0;
        s.b2 = (vh - vb * k / q + k * k) / a0;
        s.a1 = 2.0 * (k * k - 1.0) / a0;
        s.a2 = (1.0 - k / q + k * k) / a0;
        shelf.fill (s);
    }

    {
        constexpr double f0 = 38.13547087602444;
        constexpr double q = 0.5003270373238773;
        const double k = std::tan (std::numbers::pi * f0 / sampleRate);
        const double a0 = 1.0 + k / q + k * k;

        Biquad h;
        h.b0 = 1.0;
        h.b1 = -2.0;
        h.b2 = 1.0;
        h.a1 = 2.0 * (k * k - 1.0) / a0;
        h.a2 = (1.0 - k / q + k * k) / a0;
        highPass.fill (h);
    }

    reset();
}

void LoudnessMeter::reset() noexcept
{
    for (auto& b : shelf)
        b.z1 = b.z2 = 0.0;
    for (auto& b : highPass)
        b.z1 = b.z2 = 0.0;
    for (auto& t : truePeak)
        t.reset();

    ringEnergy.fill (0.0);
    ringSamples.fill (0);
    subHopIndex = 0;
    subHopFill = 0;
    subHopEnergy = 0.0;
    subHopsSeen = 0;
    samplesSeen = 0;

    momentary = shortTerm = momentaryMax = shortTermMax = negativeInfinity;

    gatingBlocks.clear();
    shortTermBlocks.clear();
}

void LoudnessMeter::process (const float* const* channels, int numSamples) noexcept
{
    for (int i = 0; i < numSamples; ++i)
    {
        for (int ch = 0; ch < numChannels; ++ch)
        {
            const auto idx = static_cast<size_t> (ch);
            const float x = channels[ch][i];
            truePeak[idx].processSample (x);
            const double y = highPass[idx].process (shelf[idx].process (static_cast<double> (x)));
            subHopEnergy += y * y;
        }

        ++samplesSeen;
        const auto idx = static_cast<size_t> (subHopIndex);
        if (++subHopFill == subHopBounds[idx + 1] - subHopBounds[idx])
            finishSubHop();
    }
}

double LoudnessMeter::windowPower (int subHops) const noexcept
{
    double energy = 0.0;
    std::int64_t samples = 0;
    for (int k = 1; k <= subHops; ++k)
    {
        const auto slot = static_cast<size_t> ((subHopsSeen - k) % shortTermSubHops);
        energy += ringEnergy[slot];
        samples += ringSamples[slot];
    }
    return samples > 0 ? energy / static_cast<double> (samples) : 0.0;
}

void LoudnessMeter::finishSubHop() noexcept
{
    const auto slot = static_cast<size_t> (subHopsSeen % shortTermSubHops);
    ringEnergy[slot] = subHopEnergy;
    ringSamples[slot] = subHopFill;
    ++subHopsSeen;

    subHopEnergy = 0.0;
    subHopFill = 0;
    subHopIndex = (subHopIndex + 1) % subHopsPerHop;
    const bool hopComplete = subHopIndex == 0;

    if (subHopsSeen >= momentarySubHops)
    {
        const double power = windowPower (momentarySubHops);
        momentary = powerToLufs (power);
        momentaryMax = std::max (momentaryMax, momentary);
        if (hopComplete)
            gatingBlocks.add (power);
    }

    if (subHopsSeen >= shortTermSubHops)
    {
        const double power = windowPower (shortTermSubHops);
        shortTerm = powerToLufs (power);
        shortTermMax = std::max (shortTermMax, shortTerm);
        if (hopComplete)
            shortTermBlocks.add (power);
    }
}

double LoudnessMeter::integratedLufs() const noexcept
{
    std::uint64_t count = 0;
    double power = 0.0;
    for (int b = 0; b < histogramBins; ++b)
    {
        count += gatingBlocks.counts[static_cast<size_t> (b)];
        power += gatingBlocks.powers[static_cast<size_t> (b)];
    }
    if (count == 0)
        return negativeInfinity;

    const double relativeGate = powerToLufs (power / static_cast<double> (count)) + integratedRelativeGateLu;

    std::uint64_t gatedCount = 0;
    double gatedPower = 0.0;
    for (int b = 0; b < histogramBins; ++b)
    {
        if (Histogram::binCentreLufs (b) > relativeGate)
        {
            gatedCount += gatingBlocks.counts[static_cast<size_t> (b)];
            gatedPower += gatingBlocks.powers[static_cast<size_t> (b)];
        }
    }
    return gatedCount > 0 ? powerToLufs (gatedPower / static_cast<double> (gatedCount)) : negativeInfinity;
}

double LoudnessMeter::loudnessRangeLu() const noexcept
{
    std::uint64_t count = 0;
    double power = 0.0;
    for (int b = 0; b < histogramBins; ++b)
    {
        count += shortTermBlocks.counts[static_cast<size_t> (b)];
        power += shortTermBlocks.powers[static_cast<size_t> (b)];
    }
    if (count == 0)
        return 0.0;

    const double relativeGate = powerToLufs (power / static_cast<double> (count)) + rangeRelativeGateLu;

    int firstBin = histogramBins;
    std::uint64_t gatedCount = 0;
    for (int b = 0; b < histogramBins; ++b)
    {
        if (Histogram::binCentreLufs (b) > relativeGate)
        {
            firstBin = std::min (firstBin, b);
            gatedCount += shortTermBlocks.counts[static_cast<size_t> (b)];
        }
    }
    if (gatedCount < 2)
        return 0.0;

    auto valueAtRank = [&] (double q)
    {
        const auto rank = static_cast<std::uint64_t> (std::llround (q * static_cast<double> (gatedCount - 1)));
        std::uint64_t seen = 0;
        for (int b = firstBin; b < histogramBins; ++b)
        {
            seen += shortTermBlocks.counts[static_cast<size_t> (b)];
            if (seen > rank)
                return Histogram::binCentreLufs (b);
        }
        return Histogram::binCentreLufs (histogramBins - 1);
    };

    return valueAtRank (0.95) - valueAtRank (0.10);
}

double LoudnessMeter::truePeakDbtp() const noexcept
{
    float peak = 0.0f;
    for (int ch = 0; ch < numChannels; ++ch)
        peak = std::max (peak, truePeak[static_cast<size_t> (ch)].peak());
    return peak > 0.0f ? 20.0 * std::log10 (static_cast<double> (peak)) : negativeInfinity;
}

double LoudnessMeter::measuredSeconds() const noexcept
{
    return static_cast<double> (samplesSeen) / sampleRate;
}

LoudnessMeter::Snapshot LoudnessMeter::snapshot() const noexcept
{
    Snapshot s;
    s.momentary = momentary;
    s.shortTerm = shortTerm;
    s.integrated = integratedLufs();
    s.momentaryMax = momentaryMax;
    s.shortTermMax = shortTermMax;
    s.range = loudnessRangeLu();
    s.truePeak = truePeakDbtp();
    s.seconds = measuredSeconds();
    return s;
}
}
