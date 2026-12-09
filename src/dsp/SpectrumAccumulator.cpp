// SPDX-License-Identifier: AGPL-3.0-or-later
#include "dsp/SpectrumAccumulator.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace mw::dsp
{
SpectrumAccumulator::SpectrumAccumulator()
    : fft (fftOrder),
      window (fftSize),
      historyLeft (fftSize),
      historyRight (fftSize),
      work (fftSize),
      powerSum (fftSize / 2 + 1)
{
    for (int i = 0; i < fftSize; ++i)
        window[static_cast<size_t> (i)] = 0.5 - 0.5 * std::cos (2.0 * std::numbers::pi * i / fftSize);
    reset();
}

void SpectrumAccumulator::prepare (double sampleRate)
{
    rate = sampleRate;
    reset();
}

void SpectrumAccumulator::reset() noexcept
{
    std::fill (historyLeft.begin(), historyLeft.end(), 0.0f);
    std::fill (historyRight.begin(), historyRight.end(), 0.0f);
    std::fill (powerSum.begin(), powerSum.end(), 0.0);
    writePos = 0;
    samplesSinceFrame = 0;
    samplesSeen = 0;
    frames = 0;
    stereo = false;
}

void SpectrumAccumulator::push (const float* left, const float* right, int numSamples) noexcept
{
    stereo = right != nullptr;
    for (int i = 0; i < numSamples; ++i)
    {
        const auto pos = static_cast<size_t> (writePos);
        historyLeft[pos] = left[i];
        historyRight[pos] = stereo ? right[i] : 0.0f;
        writePos = (writePos + 1) % fftSize;
        ++samplesSeen;

        if (++samplesSinceFrame >= hopSize && samplesSeen >= fftSize)
        {
            analyseFrame();
            samplesSinceFrame = 0;
        }
    }
}

void SpectrumAccumulator::analyseFrame() noexcept
{
    const auto analyse = [this] (const std::vector<float>& history)
    {
        for (int i = 0; i < fftSize; ++i)
        {
            const auto src = static_cast<size_t> ((writePos + i) % fftSize);
            work[static_cast<size_t> (i)] = { history[src] * window[static_cast<size_t> (i)], 0.0 };
        }
        fft.forward (work.data());
        for (size_t k = 0; k < powerSum.size(); ++k)
            powerSum[k] += std::norm (work[k]);
    };

    analyse (historyLeft);
    if (stereo)
        analyse (historyRight);
    ++frames;
}

tonal::BandValues SpectrumAccumulator::bandEnergies() const noexcept
{
    tonal::BandValues energies {};
    if (frames == 0)
        return energies;

    const auto binHz = rate / fftSize;
    for (size_t k = 1; k < powerSum.size(); ++k)
    {
        const auto f = static_cast<double> (k) * binHz;
        for (size_t b = 0; b < tonal::numBands; ++b)
        {
            if (f >= tonal::bands[b].low && f < tonal::bands[b].high)
            {
                energies[b] += powerSum[k] / static_cast<double> (frames);
                break;
            }
        }
    }
    return energies;
}
}
