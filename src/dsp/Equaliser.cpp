// SPDX-License-Identifier: AGPL-3.0-or-later
#include "dsp/Equaliser.h"

#include <algorithm>
#include <cmath>

namespace mw::dsp
{
namespace
{
bool isZero (double v) noexcept
{
    return std::fpclassify (v) == FP_ZERO;
}

bool sameSettings (const Equaliser::BandSettings& a, const Equaliser::BandSettings& b) noexcept
{
    return isZero (a.frequency - b.frequency) && isZero (a.gainDb - b.gainDb) && isZero (a.q - b.q);
}
}

void Equaliser::prepare (double newSampleRate, int channels) noexcept
{
    sampleRate = newSampleRate;
    numChannels = std::clamp (channels, 1, maxChannels);
    rampSamples = std::max (1, static_cast<int> (std::lround (sampleRate * 0.02)));
    fadeSamples = std::max (1, static_cast<int> (std::lround (sampleRate * 0.01)));

    for (int b = 0; b < numBands; ++b)
    {
        auto& band = bands[static_cast<size_t> (b)];
        band.current = band.target;
        band.rampRemaining = 0;
        updateCoefficients (b);
    }

    mix = bypassed ? 0.0 : 1.0;
    mixRemaining = 0;
    reset();
}

void Equaliser::reset() noexcept
{
    for (auto& band : bands)
        for (auto& s : band.state)
            s.reset();
}

void Equaliser::setBand (int index, const BandSettings& settings) noexcept
{
    auto& band = bands[static_cast<size_t> (index)];
    BandSettings clamped;
    clamped.frequency = std::clamp (settings.frequency, 10.0, sampleRate * 0.45);
    clamped.gainDb = std::clamp (settings.gainDb, -24.0, 24.0);
    clamped.q = std::clamp (settings.q, 0.1, 10.0);

    if (sameSettings (clamped, band.target))
        return;

    band.target = clamped;
    startRamp (band);
}

void Equaliser::setBypassed (bool shouldBypass) noexcept
{
    if (shouldBypass == bypassed)
        return;
    bypassed = shouldBypass;
    mixStep = ((bypassed ? 0.0 : 1.0) - mix) / fadeSamples;
    mixRemaining = fadeSamples;
}

void Equaliser::startRamp (BandState& band) noexcept
{
    band.logFrequencyStep = (std::log2 (band.target.frequency) - std::log2 (band.current.frequency)) / rampSamples;
    band.gainStep = (band.target.gainDb - band.current.gainDb) / rampSamples;
    band.qStep = (band.target.q - band.current.q) / rampSamples;
    band.rampRemaining = rampSamples;
}

void Equaliser::advance (BandState& band, int samples) noexcept
{
    if (band.rampRemaining <= samples)
    {
        band.current = band.target;
        band.rampRemaining = 0;
        return;
    }
    band.current.frequency = std::exp2 (std::log2 (band.current.frequency) + band.logFrequencyStep * samples);
    band.current.gainDb += band.gainStep * samples;
    band.current.q += band.qStep * samples;
    band.rampRemaining -= samples;
}

void Equaliser::updateCoefficients (int index) noexcept
{
    auto& band = bands[static_cast<size_t> (index)];
    const auto& s = band.current;
    switch (index)
    {
        case lowShelf: band.coeffs = BiquadCoefficients::lowShelf (sampleRate, s.frequency, s.gainDb, shelfQ); break;
        case highShelf: band.coeffs = BiquadCoefficients::highShelf (sampleRate, s.frequency, s.gainDb, shelfQ); break;
        default: band.coeffs = BiquadCoefficients::peaking (sampleRate, s.frequency, s.gainDb, s.q); break;
    }
}

bool Equaliser::anyRamping() const noexcept
{
    return std::any_of (bands.begin(), bands.end(), [] (const BandState& b) { return b.rampRemaining > 0; });
}

bool Equaliser::allFlat() const noexcept
{
    return std::all_of (bands.begin(), bands.end(), [] (const BandState& b) { return isZero (b.current.gainDb); });
}

bool Equaliser::isPassingThrough() const noexcept
{
    if (mixRemaining > 0)
        return false;
    if (bypassed)
        return true;
    return allFlat() && ! anyRamping();
}

double Equaliser::magnitudeDb (double frequency) const noexcept
{
    double total = 0.0;
    for (const auto& band : bands)
        total += band.coeffs.magnitudeDb (sampleRate, frequency);
    return total;
}

void Equaliser::process (float* const* channels, int numSamples) noexcept
{
    if (isPassingThrough())
    {
        reset();
        return;
    }

    int done = 0;
    while (done < numSamples)
    {
        const bool ramping = anyRamping();
        const int chunk = ramping ? std::min (coefficientInterval, numSamples - done) : numSamples - done;

        if (ramping)
        {
            for (int b = 0; b < numBands; ++b)
            {
                auto& band = bands[static_cast<size_t> (b)];
                if (band.rampRemaining > 0)
                {
                    advance (band, chunk);
                    updateCoefficients (b);
                }
            }
        }

        for (int i = done; i < done + chunk; ++i)
        {
            for (int ch = 0; ch < numChannels; ++ch)
            {
                const auto idx = static_cast<size_t> (ch);
                const double dry = channels[ch][i];
                double wet = dry;
                for (auto& band : bands)
                    wet = band.state[idx].process (band.coeffs, wet);
                channels[ch][i] = static_cast<float> (dry + (wet - dry) * mix);
            }

            if (mixRemaining > 0)
            {
                mix = --mixRemaining == 0 ? (bypassed ? 0.0 : 1.0) : mix + mixStep;
            }
        }

        done += chunk;
    }
}
}
