// SPDX-License-Identifier: AGPL-3.0-or-later
#include "dsp/MasteringChain.h"

#include <algorithm>
#include <cmath>

namespace mw::dsp
{
void MasteringChain::prepare (double sampleRate, int channels)
{
    numChannels = std::clamp (channels, 1, 2);
    rampSamples = std::max (1, static_cast<int> (std::lround (sampleRate * 0.02)));
    setSettings (current);
    equaliser.prepare (sampleRate, numChannels);
    compressor.prepare (sampleRate, numChannels);
    limiter.prepare (sampleRate, numChannels);
    outputGain = outputTarget;
    outputRemaining = 0;
}

void MasteringChain::reset() noexcept
{
    equaliser.reset();
    compressor.reset();
    limiter.reset();
}

void MasteringChain::setSettings (const Settings& settings) noexcept
{
    current = settings;
    for (int b = 0; b < Equaliser::numBands; ++b)
        equaliser.setBand (b, settings.eq[static_cast<size_t> (b)]);
    equaliser.setBypassed (settings.eqBypass);
    compressor.setSettings (settings.compressor);
    compressor.setBypassed (settings.compressorBypass);
    limiter.setSettings (settings.limiter);
    limiter.setBypassed (settings.limiterBypass);

    const double gainDb = std::clamp (settings.outputGainDb, minOutputGainDb, maxOutputGainDb);
    const double target = std::pow (10.0, gainDb / 20.0);
    if (std::fpclassify (target - outputTarget) != FP_ZERO)
    {
        outputTarget = target;
        outputStep = std::pow (outputTarget / outputGain, 1.0 / rampSamples);
        outputRemaining = rampSamples;
    }
}

void MasteringChain::process (float* const* channels, int numSamples) noexcept
{
    equaliser.process (channels, numSamples);
    compressor.process (channels, numSamples);
    limiter.process (channels, numSamples);
    applyOutputGain (channels, numSamples);
}

void MasteringChain::applyOutputGain (float* const* channels, int numSamples) noexcept
{
    if (outputRemaining == 0)
    {
        if (std::fpclassify (outputGain - 1.0) == FP_ZERO)
            return;
        for (int ch = 0; ch < numChannels; ++ch)
            for (int i = 0; i < numSamples; ++i)
                channels[ch][i] = static_cast<float> (channels[ch][i] * outputGain);
        return;
    }

    for (int i = 0; i < numSamples; ++i)
    {
        if (outputRemaining > 0)
            outputGain = --outputRemaining == 0 ? outputTarget : outputGain * outputStep;
        for (int ch = 0; ch < numChannels; ++ch)
            channels[ch][i] = static_cast<float> (channels[ch][i] * outputGain);
    }
}
}
