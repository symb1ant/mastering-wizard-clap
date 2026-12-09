// SPDX-License-Identifier: AGPL-3.0-or-later
#include "dsp/GlueCompressor.h"

#include <algorithm>
#include <cmath>

namespace mw::dsp
{
namespace
{
double onePole (double sampleRate, double milliseconds) noexcept
{
    return 1.0 - std::exp (-1.0 / (std::max (milliseconds, 0.01) * 0.001 * sampleRate));
}

constexpr double silenceFloor = 1.0e-12;
}

GlueCompressor::Settings GlueCompressor::clamp (const Settings& s) noexcept
{
    Settings c;
    c.thresholdDb = std::clamp (s.thresholdDb, -60.0, 0.0);
    c.ratio = std::clamp (s.ratio, minRatio, maxRatio);
    c.kneeDb = std::clamp (s.kneeDb, 0.0, 24.0);
    c.attackMs = std::clamp (s.attackMs, 0.1, 200.0);
    c.releaseMs = std::clamp (s.releaseMs, 5.0, 2000.0);
    c.sidechainHz = std::clamp (s.sidechainHz, 10.0, 500.0);
    c.makeupDb = std::clamp (s.makeupDb, 0.0, 24.0);
    return c;
}

double GlueCompressor::staticGainDb (double levelDb, const Settings& raw) noexcept
{
    const auto s = clamp (raw);
    const double over = levelDb - s.thresholdDb;
    const double slope = 1.0 / s.ratio - 1.0;

    if (2.0 * over <= -s.kneeDb)
        return 0.0;
    if (s.kneeDb > 0.0 && 2.0 * std::abs (over) <= s.kneeDb)
    {
        const double x = over + s.kneeDb / 2.0;
        return slope * x * x / (2.0 * s.kneeDb);
    }
    return slope * over;
}

void GlueCompressor::prepare (double newSampleRate, int channels) noexcept
{
    sampleRate = newSampleRate;
    numChannels = std::clamp (channels, 1, maxChannels);
    fadeSamples = std::max (1, static_cast<int> (std::lround (sampleRate * 0.01)));
    detectorCoeff = onePole (sampleRate, detectorWindowMs);
    makeupCoeff = onePole (sampleRate, 20.0);
    updateCoefficients();
    makeupDb = settings.makeupDb;
    mix = bypassed ? 0.0 : 1.0;
    mixRemaining = 0;
    reset();
}

void GlueCompressor::reset() noexcept
{
    for (auto& s : sidechainState)
        s.reset();
    meanSquare = 0.0;
    gainReduction = 0.0;
}

void GlueCompressor::setSettings (const Settings& raw) noexcept
{
    const auto next = clamp (raw);
    const bool coefficientsChanged = std::fpclassify (next.attackMs - settings.attackMs) != FP_ZERO
                                     || std::fpclassify (next.releaseMs - settings.releaseMs) != FP_ZERO
                                     || std::fpclassify (next.sidechainHz - settings.sidechainHz) != FP_ZERO;
    settings = next;
    if (coefficientsChanged)
        updateCoefficients();
}

void GlueCompressor::updateCoefficients() noexcept
{
    attackCoeff = onePole (sampleRate, settings.attackMs);
    releaseCoeff = onePole (sampleRate, settings.releaseMs);
    sidechain = BiquadCoefficients::highPass (sampleRate, settings.sidechainHz);
}

void GlueCompressor::setBypassed (bool shouldBypass) noexcept
{
    if (shouldBypass == bypassed)
        return;
    bypassed = shouldBypass;
    mixStep = ((bypassed ? 0.0 : 1.0) - mix) / fadeSamples;
    mixRemaining = fadeSamples;
}

void GlueCompressor::process (float* const* channels, int numSamples) noexcept
{
    if (isPassingThrough())
    {
        reset();
        makeupDb = settings.makeupDb;
        return;
    }

    for (int i = 0; i < numSamples; ++i)
    {
        double power = 0.0;
        for (int ch = 0; ch < numChannels; ++ch)
        {
            const double s = sidechainState[static_cast<size_t> (ch)].process (sidechain, channels[ch][i]);
            power += s * s;
        }
        meanSquare += detectorCoeff * (power / numChannels - meanSquare);

        const double levelDb = 10.0 * std::log10 (meanSquare + silenceFloor);
        const double target = staticGainDb (levelDb, settings);
        const double coeff = target < gainReduction ? attackCoeff : releaseCoeff;
        gainReduction += coeff * (target - gainReduction);
        makeupDb += makeupCoeff * (settings.makeupDb - makeupDb);

        const double gain = std::pow (10.0, (gainReduction + makeupDb) / 20.0);
        for (int ch = 0; ch < numChannels; ++ch)
        {
            const double dry = channels[ch][i];
            channels[ch][i] = static_cast<float> (dry + (dry * gain - dry) * mix);
        }

        if (mixRemaining > 0)
            mix = --mixRemaining == 0 ? (bypassed ? 0.0 : 1.0) : mix + mixStep;
    }
}
}
