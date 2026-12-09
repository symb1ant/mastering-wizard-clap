// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "dsp/Biquad.h"

#include <array>

namespace mw::dsp
{
class GlueCompressor
{
public:
    static constexpr int maxChannels = 2;
    static constexpr double minRatio = 1.5;
    static constexpr double maxRatio = 4.0;
    static constexpr double detectorWindowMs = 10.0;

    struct Settings
    {
        double thresholdDb = -18.0;
        double ratio = 2.0;
        double kneeDb = 6.0;
        double attackMs = 10.0;
        double releaseMs = 150.0;
        double sidechainHz = 80.0;
        double makeupDb = 0.0;
    };

    void prepare (double sampleRate, int numChannels) noexcept;
    void reset() noexcept;

    void setSettings (const Settings& settings) noexcept;
    void setBypassed (bool shouldBypass) noexcept;
    void process (float* const* channels, int numSamples) noexcept;

    double gainReductionDb() const noexcept { return gainReduction; }
    bool isPassingThrough() const noexcept { return bypassed && mixRemaining == 0; }

    static double staticGainDb (double levelDb, const Settings& settings) noexcept;
    static Settings clamp (const Settings& settings) noexcept;

private:
    void updateCoefficients() noexcept;

    double sampleRate = 48000.0;
    int numChannels = 2;
    Settings settings;

    BiquadCoefficients sidechain;
    std::array<BiquadState, maxChannels> sidechainState {};
    double detectorCoeff = 0.0;
    double attackCoeff = 0.0;
    double releaseCoeff = 0.0;
    double makeupCoeff = 0.0;

    double meanSquare = 0.0;
    double gainReduction = 0.0;
    double makeupDb = 0.0;

    bool bypassed = false;
    int fadeSamples = 480;
    double mix = 1.0;
    double mixStep = 0.0;
    int mixRemaining = 0;
};
}
