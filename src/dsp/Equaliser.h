// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "dsp/Biquad.h"

#include <array>

namespace mw::dsp
{
class Equaliser
{
public:
    static constexpr int maxChannels = 2;
    static constexpr double shelfQ = 0.7071067811865476;

    enum Band
    {
        lowShelf,
        bell1,
        bell2,
        highShelf,
        numBands
    };

    struct BandSettings
    {
        double frequency = 1000.0;
        double gainDb = 0.0;
        double q = 1.0;
    };

    void prepare (double sampleRate, int numChannels) noexcept;
    void reset() noexcept;

    void setBand (int band, const BandSettings& settings) noexcept;
    void setBypassed (bool shouldBypass) noexcept;
    void process (float* const* channels, int numSamples) noexcept;

    BiquadCoefficients coefficients (int band) const noexcept { return bands[static_cast<size_t> (band)].coeffs; }
    double magnitudeDb (double frequency) const noexcept;
    bool isPassingThrough() const noexcept;

private:
    struct BandState
    {
        BandSettings current;
        BandSettings target;
        double logFrequencyStep = 0.0;
        double gainStep = 0.0;
        double qStep = 0.0;
        int rampRemaining = 0;
        BiquadCoefficients coeffs;
        std::array<BiquadState, maxChannels> state {};
    };

    static constexpr int coefficientInterval = 16;

    void startRamp (BandState& band) noexcept;
    void advance (BandState& band, int samples) noexcept;
    void updateCoefficients (int band) noexcept;
    bool anyRamping() const noexcept;
    bool allFlat() const noexcept;

    double sampleRate = 48000.0;
    int numChannels = 2;
    int rampSamples = 960;
    int fadeSamples = 480;
    std::array<BandState, numBands> bands {};

    bool bypassed = false;
    double mix = 1.0;
    double mixStep = 0.0;
    int mixRemaining = 0;
};
}
