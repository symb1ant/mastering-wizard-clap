// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "dsp/Fft.h"
#include "dsp/TonalBalance.h"

#include <complex>
#include <cstdint>
#include <vector>

namespace mw::dsp
{
class SpectrumAccumulator
{
public:
    static constexpr int fftOrder = 13;
    static constexpr int fftSize = 1 << fftOrder;
    static constexpr int hopSize = fftSize / 2;

    SpectrumAccumulator();

    void prepare (double sampleRate);
    void reset() noexcept;
    void push (const float* left, const float* right, int numSamples) noexcept;

    std::int64_t framesAnalysed() const noexcept { return frames; }
    double sampleRate() const noexcept { return rate; }
    tonal::BandValues bandEnergies() const noexcept;

private:
    void analyseFrame() noexcept;

    Fft fft;
    double rate = 48000.0;
    std::vector<double> window;
    std::vector<float> historyLeft;
    std::vector<float> historyRight;
    std::vector<std::complex<double>> work;
    std::vector<double> powerSum;
    int writePos = 0;
    int samplesSinceFrame = 0;
    std::int64_t samplesSeen = 0;
    std::int64_t frames = 0;
    bool stereo = false;
};
}
