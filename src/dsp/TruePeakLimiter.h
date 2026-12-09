// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <array>
#include <vector>

namespace mw::dsp
{
class TruePeakLimiter
{
public:
    static constexpr int maxChannels = 2;
    static constexpr double lookaheadMs = 2.0;
    static constexpr int oversampling = 8;
    static constexpr int tapsPerPhase = 32;
    static constexpr int detectorSpan = tapsPerPhase / 2 + 1;
    static constexpr double marginDb = 0.1;

    struct Settings
    {
        double driveDb = 0.0;
        double ceilingDb = -1.0;
        double releaseMs = 100.0;
    };

    void prepare (double sampleRate, int numChannels);
    void reset() noexcept;

    void setSettings (const Settings& settings) noexcept;
    void setBypassed (bool shouldBypass) noexcept;
    void process (float* const* channels, int numSamples) noexcept;

    int latencySamples() const noexcept { return delay; }
    double gainReductionDb() const noexcept;

    static Settings clamp (const Settings& settings) noexcept;

    class PeakDetector
    {
    public:
        PeakDetector();
        void reset() noexcept;
        double process (float x) noexcept;

    private:
        std::array<double, oversampling * tapsPerPhase> coeffs {};
        std::array<double, 2 * tapsPerPhase> history {};
        int writePos = 0;
    };

private:
    double nextGain (double requiredGain) noexcept;

    double sampleRate = 48000.0;
    int numChannels = 2;
    Settings settings;

    int averageLength = 96;
    int holdLength = 109;
    int delay = 108;

    std::array<PeakDetector, maxChannels> detectors {};
    std::array<std::vector<float>, maxChannels> wetDelay;
    std::array<std::vector<float>, maxChannels> dryDelay;
    int delayPos = 0;

    std::vector<double> minValues;
    std::vector<long long> minIndices;
    int minHead = 0;
    int minSize = 0;
    long long sampleIndex = 0;

    std::vector<double> averageRing;
    int averagePos = 0;
    double averageSum = 0.0;
    int samplesSinceResum = 0;

    double envelope = 1.0;
    double releaseCoeff = 0.0;
    double ceilingGain = 1.0;

    double driveGain = 1.0;
    double driveTarget = 1.0;
    double driveStep = 0.0;
    int driveRemaining = 0;
    int rampSamples = 960;

    bool bypassed = false;
    int fadeSamples = 480;
    double mix = 1.0;
    double mixStep = 0.0;
    int mixRemaining = 0;
};
}
