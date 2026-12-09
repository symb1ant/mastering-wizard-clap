// SPDX-License-Identifier: AGPL-3.0-or-later
#include "analysis/TonalAnalyser.h"

#include <chrono>
#include <algorithm>
#include <cmath>

namespace mw::analysis
{
namespace
{
constexpr int drainChunk = 4096;
constexpr auto pollInterval = std::chrono::milliseconds (20);
}

TonalAnalyser::TonalAnalyser (double secondsToCapture)
    : scratchLeft (drainChunk),
      scratchRight (drainChunk),
      captureSeconds (secondsToCapture)
{
    worker = std::thread ([this] { run(); });
}

TonalAnalyser::~TonalAnalyser()
{
    running.store (false, std::memory_order_release);
    if (worker.joinable())
        worker.join();
}

void TonalAnalyser::prepare (double sampleRate) noexcept
{
    requestedRate.store (sampleRate, std::memory_order_release);
}

void TonalAnalyser::beginSession (std::uint32_t session) noexcept
{
    requestedSession.store (session, std::memory_order_release);
}

void TonalAnalyser::push (const float* left, const float* right, int numSamples) noexcept
{
    fifo.push (left, right, numSamples);
}

bool TonalAnalyser::read (TonalSnapshot& out) noexcept
{
    return snapshots.read (out);
}

void TonalAnalyser::run()
{
    while (running.load (std::memory_order_acquire))
    {
        drain();
        std::this_thread::sleep_for (pollInterval);
    }
}

void TonalAnalyser::drain()
{
    const auto rate = requestedRate.load (std::memory_order_acquire);
    const auto session = requestedSession.load (std::memory_order_acquire);

    const bool rateChanged = std::abs (rate - activeRate) > 0.5;

    if (rateChanged || session != activeSession)
    {
        fifo.discardAll();
        if (rateChanged)
            accumulator.prepare (rate);
        else
            accumulator.reset();
        activeRate = rate;
        activeSession = session;
        droppedAtSessionStart = fifo.droppedFrames();
        snapshots.publish ({ activeSession, {}, 0, 0 });

        const std::scoped_lock lock (captureMutex);
        const auto capacity = static_cast<size_t> (std::max (1.0, captureSeconds * rate));
        if (captureLeft.size() != capacity)
        {
            captureLeft.assign (capacity, 0.0f);
            captureRight.assign (capacity, 0.0f);
        }
        captureFrames = 0;
        captureSession = session;
        captureRate = rate;
    }

    bool any = false;
    for (;;)
    {
        const auto n = fifo.pop (scratchLeft.data(), scratchRight.data(), drainChunk);
        if (n == 0)
            break;
        accumulator.push (scratchLeft.data(), scratchRight.data(), n);
        appendCapture (scratchLeft.data(), scratchRight.data(), n);
        any = true;
    }

    if (any)
        snapshots.publish ({ activeSession, accumulator.bandEnergies(), accumulator.framesAnalysed(),
                             fifo.droppedFrames() - droppedAtSessionStart });
}

void TonalAnalyser::appendCapture (const float* left, const float* right, int numFrames)
{
    const std::scoped_lock lock (captureMutex);
    const auto capacity = static_cast<std::int64_t> (captureLeft.size());
    if (capacity == 0)
        return;
    for (int i = 0; i < numFrames; ++i)
    {
        const auto slot = static_cast<size_t> ((captureFrames + i) % capacity);
        captureLeft[slot] = left[i];
        captureRight[slot] = right[i];
    }
    captureFrames += numFrames;
}

bool TonalAnalyser::copyCapture (std::uint32_t session, CapturedAudio& out) const
{
    const std::scoped_lock lock (captureMutex);
    if (session != captureSession || captureFrames == 0)
        return false;

    const auto capacity = static_cast<std::int64_t> (captureLeft.size());
    const auto frames = std::min (captureFrames, capacity);
    const auto first = captureFrames - frames;
    out.sampleRate = captureRate;
    out.left.resize (static_cast<size_t> (frames));
    out.right.resize (static_cast<size_t> (frames));
    for (std::int64_t i = 0; i < frames; ++i)
    {
        const auto slot = static_cast<size_t> ((first + i) % capacity);
        out.left[static_cast<size_t> (i)] = captureLeft[slot];
        out.right[static_cast<size_t> (i)] = captureRight[slot];
    }
    return true;
}
}
