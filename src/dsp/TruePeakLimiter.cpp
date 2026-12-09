// SPDX-License-Identifier: AGPL-3.0-or-later
#include "dsp/TruePeakLimiter.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace mw::dsp
{
namespace
{
constexpr double fullRecoveryThreshold = 1.0e-6;
constexpr double kaiserBeta = 8.0;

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

TruePeakLimiter::PeakDetector::PeakDetector()
{
    constexpr int numTaps = oversampling * tapsPerPhase;
    const double centre = (numTaps - 1) * 0.5;
    const double cutoff = 0.5 / oversampling;
    const double i0Beta = besselI0 (kaiserBeta);

    double sum = 0.0;
    for (int n = 0; n < numTaps; ++n)
    {
        const double t = n - centre;
        const double arg = 2.0 * cutoff * t;
        const double sinc = std::abs (arg) < 1.0e-12 ? 1.0 : std::sin (std::numbers::pi * arg) / (std::numbers::pi * arg);
        const double r = t / centre;
        const double window = besselI0 (kaiserBeta * std::sqrt (std::max (0.0, 1.0 - r * r))) / i0Beta;
        coeffs[static_cast<size_t> (n)] = sinc * window;
        sum += coeffs[static_cast<size_t> (n)];
    }
    for (auto& c : coeffs)
        c *= oversampling / sum;
}

void TruePeakLimiter::PeakDetector::reset() noexcept
{
    history.fill (0.0);
    writePos = 0;
}

double TruePeakLimiter::PeakDetector::process (float x) noexcept
{
    writePos = writePos == 0 ? tapsPerPhase - 1 : writePos - 1;
    history[static_cast<size_t> (writePos)] = x;
    history[static_cast<size_t> (writePos + tapsPerPhase)] = x;

    const double* recent = history.data() + writePos;
    double peak = std::abs (static_cast<double> (x));
    for (int phase = 0; phase < oversampling; ++phase)
    {
        double y = 0.0;
        for (int k = 0; k < tapsPerPhase; ++k)
            y += coeffs[static_cast<size_t> (phase + oversampling * k)] * recent[k];
        peak = std::max (peak, std::abs (y));
    }
    return peak;
}

TruePeakLimiter::Settings TruePeakLimiter::clamp (const Settings& s) noexcept
{
    Settings c;
    c.driveDb = std::clamp (s.driveDb, 0.0, 24.0);
    c.ceilingDb = std::clamp (s.ceilingDb, -6.0, 0.0);
    c.releaseMs = std::clamp (s.releaseMs, 1.0, 2000.0);
    return c;
}

void TruePeakLimiter::prepare (double newSampleRate, int channels)
{
    sampleRate = newSampleRate;
    numChannels = std::clamp (channels, 1, maxChannels);

    averageLength = std::max (1, static_cast<int> (std::lround (sampleRate * lookaheadMs / 1000.0)));
    holdLength = averageLength + detectorSpan;
    delay = averageLength - 1 + detectorSpan;

    for (int ch = 0; ch < maxChannels; ++ch)
    {
        wetDelay[static_cast<size_t> (ch)].assign (static_cast<size_t> (delay), 0.0f);
        dryDelay[static_cast<size_t> (ch)].assign (static_cast<size_t> (delay), 0.0f);
    }
    minValues.assign (static_cast<size_t> (holdLength + 1), 1.0);
    minIndices.assign (static_cast<size_t> (holdLength + 1), 0);
    averageRing.assign (static_cast<size_t> (averageLength), 1.0);

    rampSamples = std::max (1, static_cast<int> (std::lround (sampleRate * 0.02)));
    fadeSamples = std::max (1, static_cast<int> (std::lround (sampleRate * 0.01)));

    releaseCoeff = 1.0 - std::exp (-1.0 / (settings.releaseMs * 0.001 * sampleRate));
    driveTarget = std::pow (10.0, settings.driveDb / 20.0);
    driveGain = driveTarget;
    driveRemaining = 0;
    mix = bypassed ? 0.0 : 1.0;
    mixRemaining = 0;

    reset();
}

void TruePeakLimiter::reset() noexcept
{
    for (auto& d : detectors)
        d.reset();
    for (auto& line : wetDelay)
        std::fill (line.begin(), line.end(), 0.0f);
    for (auto& line : dryDelay)
        std::fill (line.begin(), line.end(), 0.0f);
    delayPos = 0;

    minHead = 0;
    minSize = 0;
    sampleIndex = 0;

    std::fill (averageRing.begin(), averageRing.end(), 1.0);
    averagePos = 0;
    averageSum = static_cast<double> (averageLength);
    samplesSinceResum = 0;

    envelope = 1.0;
}

void TruePeakLimiter::setSettings (const Settings& raw) noexcept
{
    const auto next = clamp (raw);
    if (std::fpclassify (next.releaseMs - settings.releaseMs) != FP_ZERO)
        releaseCoeff = 1.0 - std::exp (-1.0 / (next.releaseMs * 0.001 * sampleRate));

    ceilingGain = std::pow (10.0, (next.ceilingDb - marginDb) / 20.0);

    const double newDrive = std::pow (10.0, next.driveDb / 20.0);
    if (std::fpclassify (newDrive - driveTarget) != FP_ZERO)
    {
        driveTarget = newDrive;
        driveStep = (driveTarget - driveGain) / rampSamples;
        driveRemaining = rampSamples;
    }
    settings = next;
}

void TruePeakLimiter::setBypassed (bool shouldBypass) noexcept
{
    if (shouldBypass == bypassed)
        return;
    bypassed = shouldBypass;
    mixStep = ((bypassed ? 0.0 : 1.0) - mix) / fadeSamples;
    mixRemaining = fadeSamples;
}

double TruePeakLimiter::gainReductionDb() const noexcept
{
    return 20.0 * std::log10 (envelope);
}

double TruePeakLimiter::nextGain (double required) noexcept
{
    const int capacity = holdLength + 1;
    while (minSize > 0)
    {
        const auto back = static_cast<size_t> ((minHead + minSize - 1) % capacity);
        if (minValues[back] < required)
            break;
        --minSize;
    }
    const auto slot = static_cast<size_t> ((minHead + minSize) % capacity);
    minValues[slot] = required;
    minIndices[slot] = sampleIndex;
    ++minSize;

    while (minIndices[static_cast<size_t> (minHead)] <= sampleIndex - holdLength)
    {
        minHead = (minHead + 1) % capacity;
        --minSize;
    }
    const double held = minValues[static_cast<size_t> (minHead)];
    ++sampleIndex;

    auto& oldest = averageRing[static_cast<size_t> (averagePos)];
    averageSum += held - oldest;
    oldest = held;
    averagePos = (averagePos + 1) % averageLength;
    if (++samplesSinceResum >= averageLength)
    {
        averageSum = 0.0;
        for (auto v : averageRing)
            averageSum += v;
        samplesSinceResum = 0;
    }
    const double averaged = std::min (1.0, averageSum / averageLength);

    if (averaged < envelope)
        envelope = averaged;
    else
    {
        envelope += (averaged - envelope) * releaseCoeff;
        if (averaged - envelope < fullRecoveryThreshold)
            envelope = averaged;
    }
    return envelope;
}

void TruePeakLimiter::process (float* const* channels, int numSamples) noexcept
{
    for (int i = 0; i < numSamples; ++i)
    {
        if (driveRemaining > 0)
            driveGain = --driveRemaining == 0 ? driveTarget : driveGain + driveStep;

        double peak = 0.0;
        std::array<float, maxChannels> driven {};
        for (int ch = 0; ch < numChannels; ++ch)
        {
            const auto idx = static_cast<size_t> (ch);
            driven[idx] = static_cast<float> (channels[ch][i] * driveGain);
            peak = std::max (peak, detectors[idx].process (driven[idx]));
        }

        const double required = peak > ceilingGain ? ceilingGain / peak : 1.0;
        const double gain = nextGain (required);

        const auto pos = static_cast<size_t> (delayPos);
        for (int ch = 0; ch < numChannels; ++ch)
        {
            const auto idx = static_cast<size_t> (ch);
            const double wet = wetDelay[idx][pos] * gain;
            const double dry = dryDelay[idx][pos];
            wetDelay[idx][pos] = driven[idx];
            dryDelay[idx][pos] = channels[ch][i];
            channels[ch][i] = static_cast<float> (dry + (wet - dry) * mix);
        }
        delayPos = (delayPos + 1) % delay;

        if (mixRemaining > 0)
            mix = --mixRemaining == 0 ? (bypassed ? 0.0 : 1.0) : mix + mixStep;
    }
}
}
