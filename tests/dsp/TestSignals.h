// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "dsp/LoudnessMeter.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <numbers>
#include <vector>

namespace mw::test
{
struct StereoSignal
{
    double sampleRate = 48000.0;
    std::vector<float> left;
    std::vector<float> right;

    StereoSignal() = default;
    explicit StereoSignal (double rate) : sampleRate (rate) {}

    void appendSine (double seconds, double amplitudeDbfs, double frequency = 1000.0)
    {
        const auto amplitude = std::pow (10.0, amplitudeDbfs / 20.0);
        const auto count = static_cast<size_t> (std::llround (seconds * sampleRate));
        const auto offset = left.size();
        for (size_t i = 0; i < count; ++i)
        {
            const auto t = static_cast<double> (offset + i) / sampleRate;
            const auto s = static_cast<float> (amplitude * std::sin (2.0 * std::numbers::pi * frequency * t));
            left.push_back (s);
            right.push_back (s);
        }
    }

    void appendSilence (double seconds)
    {
        const auto count = static_cast<size_t> (std::llround (seconds * sampleRate));
        left.insert (left.end(), count, 0.0f);
        right.insert (right.end(), count, 0.0f);
    }

    int size() const { return static_cast<int> (left.size()); }
};

inline void feed (mw::dsp::LoudnessMeter& meter, const StereoSignal& signal, int blockSize = 512,
                  const std::function<void (const mw::dsp::LoudnessMeter&, int)>& afterBlock = {})
{
    const auto total = signal.size();
    for (int start = 0; start < total; start += blockSize)
    {
        const auto n = std::min (blockSize, total - start);
        const float* channels[] = { signal.left.data() + start, signal.right.data() + start };
        meter.process (channels, n);
        if (afterBlock)
            afterBlock (meter, start + n);
    }
}

inline mw::dsp::LoudnessMeter measure (const StereoSignal& signal, int blockSize = 512)
{
    mw::dsp::LoudnessMeter meter;
    meter.prepare (signal.sampleRate, 2);
    feed (meter, signal, blockSize);
    return meter;
}

namespace ebu3341
{
inline StereoSignal case1 (double rate = 48000.0)
{
    StereoSignal s (rate);
    s.appendSine (20.0, -23.0);
    return s;
}

inline StereoSignal case2 (double rate = 48000.0)
{
    StereoSignal s (rate);
    s.appendSine (20.0, -33.0);
    return s;
}

inline StereoSignal case3 (double rate = 48000.0)
{
    StereoSignal s (rate);
    s.appendSine (10.0, -36.0);
    s.appendSine (60.0, -23.0);
    s.appendSine (10.0, -36.0);
    return s;
}

inline StereoSignal case4 (double rate = 48000.0)
{
    StereoSignal s (rate);
    s.appendSine (10.0, -72.0);
    s.appendSine (10.0, -36.0);
    s.appendSine (60.0, -23.0);
    s.appendSine (10.0, -36.0);
    s.appendSine (10.0, -72.0);
    return s;
}

inline StereoSignal case5 (double rate = 48000.0)
{
    StereoSignal s (rate);
    s.appendSine (20.0, -26.0);
    s.appendSine (20.1, -20.0);
    s.appendSine (20.0, -26.0);
    return s;
}

inline StereoSignal case9 (double rate = 48000.0)
{
    StereoSignal s (rate);
    for (int i = 0; i < 20; ++i)
    {
        s.appendSine (1.34, -20.0);
        s.appendSine (1.66, -30.0);
    }
    return s;
}

inline StereoSignal burst (double leadSeconds, double burstSeconds, double rate = 48000.0)
{
    StereoSignal s (rate);
    s.appendSilence (leadSeconds);
    s.appendSine (burstSeconds, -23.0);
    s.appendSilence (4.0);
    return s;
}
}
}
