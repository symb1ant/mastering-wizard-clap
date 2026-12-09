// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "dsp/Equaliser.h"
#include "dsp/GlueCompressor.h"
#include "dsp/TruePeakLimiter.h"

#include <array>

namespace mw::dsp
{
class MasteringChain
{
public:
    static constexpr double minOutputGainDb = -24.0;
    static constexpr double maxOutputGainDb = 0.0;

    struct Settings
    {
        std::array<Equaliser::BandSettings, Equaliser::numBands> eq { { { 100.0, 0.0, Equaliser::shelfQ },
                                                                       { 400.0, 0.0, 1.0 },
                                                                       { 3000.0, 0.0, 1.0 },
                                                                       { 8000.0, 0.0, Equaliser::shelfQ } } };
        bool eqBypass = false;
        GlueCompressor::Settings compressor;
        bool compressorBypass = true;
        TruePeakLimiter::Settings limiter;
        bool limiterBypass = true;
        double outputGainDb = 0.0;
    };

    void prepare (double sampleRate, int numChannels);
    void reset() noexcept;
    void setSettings (const Settings& settings) noexcept;
    void process (float* const* channels, int numSamples) noexcept;

    int latencySamples() const noexcept { return limiter.latencySamples(); }
    const Settings& settings() const noexcept { return current; }

private:
    void applyOutputGain (float* const* channels, int numSamples) noexcept;

    Settings current;
    Equaliser equaliser;
    GlueCompressor compressor;
    TruePeakLimiter limiter;

    int numChannels = 2;
    int rampSamples = 960;
    double outputGain = 1.0;
    double outputTarget = 1.0;
    double outputStep = 1.0;
    int outputRemaining = 0;
};
}
