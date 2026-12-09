// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "dsp/SpectrumAccumulator.h"
#include "dsp/TonalBalance.h"
#include "util/LatestValue.h"
#include "util/StereoFifo.h"

#include <atomic>
#include <cstdint>
#include <mutex>
#include <thread>
#include <vector>

namespace mw::analysis
{
struct TonalSnapshot
{
    std::uint32_t session = 0;
    dsp::tonal::BandValues energies {};
    std::int64_t frames = 0;
    std::uint64_t dropped = 0;
};

struct CapturedAudio
{
    double sampleRate = 0.0;
    std::vector<float> left;
    std::vector<float> right;
};

class TonalAnalyser
{
public:
    static constexpr int fifoFrames = 1 << 17;
    static constexpr double defaultCaptureSeconds = 60.0;

    explicit TonalAnalyser (double captureSeconds = defaultCaptureSeconds);
    ~TonalAnalyser();

    TonalAnalyser (const TonalAnalyser&) = delete;
    TonalAnalyser& operator= (const TonalAnalyser&) = delete;

    void prepare (double sampleRate) noexcept;
    void beginSession (std::uint32_t session) noexcept;
    void push (const float* left, const float* right, int numSamples) noexcept;
    bool read (TonalSnapshot& out) noexcept;
    bool copyCapture (std::uint32_t session, CapturedAudio& out) const;

private:
    void run();
    void drain();
    void appendCapture (const float* left, const float* right, int numFrames);

    util::StereoFifo fifo { fifoFrames };
    util::LatestValue<TonalSnapshot> snapshots;
    std::atomic<double> requestedRate { 48000.0 };
    std::atomic<std::uint32_t> requestedSession { 0 };
    std::atomic<bool> running { true };

    dsp::SpectrumAccumulator accumulator;
    std::vector<float> scratchLeft;
    std::vector<float> scratchRight;
    double activeRate = 0.0;
    std::uint32_t activeSession = 0;
    std::uint64_t droppedAtSessionStart = 0;

    const double captureSeconds;
    mutable std::mutex captureMutex;
    std::vector<float> captureLeft;
    std::vector<float> captureRight;
    std::int64_t captureFrames = 0;
    std::uint32_t captureSession = 0;
    double captureRate = 0.0;

    std::thread worker;
};
}
