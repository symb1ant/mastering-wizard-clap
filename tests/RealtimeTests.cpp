// SPDX-License-Identifier: AGPL-3.0-or-later
#include "PluginProcessor.h"
#include "dsp/TestSignals.h"
#include "util/StereoFifo.h"

#include <catch2/catch_test_macros.hpp>

#include <cstdlib>
#include <new>
#include <vector>

namespace
{
thread_local bool countingAllocations = false;
thread_local std::size_t allocationCount = 0;

void* allocate (std::size_t size)
{
    if (countingAllocations)
        ++allocationCount;
    if (auto* p = std::malloc (size == 0 ? 1 : size))
        return p;
    throw std::bad_alloc();
}

class AllocationCounter
{
public:
    AllocationCounter()
    {
        allocationCount = 0;
        countingAllocations = true;
    }

    ~AllocationCounter() { countingAllocations = false; }

    std::size_t count() const { return allocationCount; }
};
}

void* operator new (std::size_t size) { return allocate (size); }
void* operator new[] (std::size_t size) { return allocate (size); }
void* operator new (std::size_t size, const std::nothrow_t&) noexcept
{
    try { return allocate (size); } catch (...) { return nullptr; }
}
void* operator new[] (std::size_t size, const std::nothrow_t&) noexcept
{
    try { return allocate (size); } catch (...) { return nullptr; }
}
void operator delete (void* p) noexcept { std::free (p); }
void operator delete[] (void* p) noexcept { std::free (p); }
void operator delete (void* p, std::size_t) noexcept { std::free (p); }
void operator delete[] (void* p, std::size_t) noexcept { std::free (p); }

TEST_CASE ("Allocation counter detects allocations", "[realtime]")
{
    std::size_t counted = 0;
    {
        static int* volatile sink = nullptr;
        AllocationCounter counter;
        sink = new int (3);
        counted = counter.count();
        delete sink;
    }
    CHECK (counted == 1);
}

TEST_CASE ("processBlock never allocates", "[realtime]")
{
    juce::ScopedJuceInitialiser_GUI init;
    MasteringWizardProcessor p;
    constexpr int blockSize = 256;
    p.prepareToPlay (48000.0, blockSize);

    mw::test::StereoSignal signal;
    signal.appendSine (1.0, -20.0);
    juce::AudioBuffer<float> buffer (2, blockSize);
    juce::MidiBuffer midi;
    auto* gain = p.getValueTreeState().getParameter (MasteringWizardProcessor::gainParamId);

    auto runSecond = [&]
    {
        for (int start = 0; start + blockSize <= signal.size(); start += blockSize)
        {
            buffer.copyFrom (0, 0, signal.left.data() + start, blockSize);
            buffer.copyFrom (1, 0, signal.right.data() + start, blockSize);
            p.processBlock (buffer, midi);
        }
    };

    std::size_t idle = 0, learning = 0, afterReset = 0, smoothing = 0;

    { AllocationCounter c; runSecond(); idle = c.count(); }

    p.startLearn();
    { AllocationCounter c; runSecond(); runSecond(); runSecond(); runSecond(); learning = c.count(); }

    p.resetLiveMeter();
    { AllocationCounter c; runSecond(); afterReset = c.count(); }

    gain->setValueNotifyingHost (gain->convertTo0to1 (-6.0f));
    { AllocationCounter c; runSecond(); smoothing = c.count(); }

    CHECK (p.stopLearn());

    CHECK (idle == 0);
    CHECK (learning == 0);
    CHECK (afterReset == 0);
    CHECK (smoothing == 0);
}

TEST_CASE ("processBlock never allocates while feeding tonal analysis", "[realtime][tonal]")
{
    juce::ScopedJuceInitialiser_GUI init;
    MasteringWizardProcessor p;
    constexpr int blockSize = 512;
    p.prepareToPlay (48000.0, blockSize);

    mw::test::StereoSignal signal;
    signal.appendSine (10.0, -20.0, 220.0);
    juce::AudioBuffer<float> buffer (2, blockSize);
    juce::MidiBuffer midi;

    auto runAll = [&]
    {
        for (int start = 0; start + blockSize <= signal.size(); start += blockSize)
        {
            buffer.copyFrom (0, 0, signal.left.data() + start, blockSize);
            buffer.copyFrom (1, 0, signal.right.data() + start, blockSize);
            p.processBlock (buffer, midi);
        }
    };

    std::size_t firstSession = 0, secondSession = 0;

    p.startLearn();
    { AllocationCounter c; runAll(); firstSession = c.count(); }
    const auto dropped = p.readTonalSnapshot().dropped;

    p.startLearn();
    { AllocationCounter c; runAll(); secondSession = c.count(); }
    p.stopLearn();

    INFO ("frames dropped while running faster than real time: " << dropped);
    CHECK (firstSession == 0);
    CHECK (secondSession == 0);
}

TEST_CASE ("Pushing into a full FIFO drops frames without allocating", "[realtime][tonal]")
{
    mw::util::StereoFifo fifo (64);
    std::vector<float> left (256, 0.5f), right (256, 0.5f);

    std::size_t allocations = 0;
    int accepted = 0;
    {
        AllocationCounter c;
        accepted += fifo.push (left.data(), right.data(), 256);
        accepted += fifo.push (left.data(), right.data(), 256);
        allocations = c.count();
    }

    CHECK (accepted == 64);
    CHECK (fifo.droppedFrames() == 448);
    CHECK (allocations == 0);
}

TEST_CASE ("processBlock never allocates with every stage running", "[realtime][chain]")
{
    juce::ScopedJuceInitialiser_GUI init;
    MasteringWizardProcessor p;
    auto& state = p.getValueTreeState();
    const auto set = [&state] (const char* id, float value)
    {
        auto* param = state.getParameter (id);
        param->setValueNotifyingHost (param->convertTo0to1 (value));
    };
    set (mw::params::compBypass, 0.0f);
    set (mw::params::limBypass, 0.0f);
    set (mw::params::limDrive, 12.0f);
    constexpr int blockSize = 256;
    p.prepareToPlay (48000.0, blockSize);

    mw::test::StereoSignal signal;
    signal.appendSine (1.0, -6.0, 300.0);
    juce::AudioBuffer<float> buffer (2, blockSize);
    juce::MidiBuffer midi;

    std::size_t allocations = 0;
    {
        AllocationCounter c;
        int block = 0;
        for (int round = 0; round < 3; ++round)
        {
            for (int start = 0; start + blockSize <= signal.size(); start += blockSize, ++block)
            {
                if (block % 40 == 0)
                {
                    set (mw::params::eqBell1Gain, static_cast<float> ((block / 40) % 7) - 3.0f);
                    set (mw::params::compThreshold, -10.0f - static_cast<float> (block % 20));
                    set (mw::params::eqBypass, (block / 40) % 2 == 0 ? 1.0f : 0.0f);
                    set (mw::params::limCeiling, -0.5f - static_cast<float> ((block / 40) % 3));
                }
                buffer.copyFrom (0, 0, signal.left.data() + start, blockSize);
                buffer.copyFrom (1, 0, signal.right.data() + start, blockSize);
                p.processBlock (buffer, midi);
            }
        }
        allocations = c.count();
    }
    CHECK (allocations == 0);
}

TEST_CASE ("processBlock never allocates while switching A/B and bypass", "[realtime][ab]")
{
    juce::ScopedJuceInitialiser_GUI init;
    MasteringWizardProcessor p;
    constexpr int blockSize = 512;
    p.prepareToPlay (48000.0, blockSize);
    auto* bypass = p.getValueTreeState().getParameter (mw::params::bypass);

    mw::test::StereoSignal signal;
    signal.appendSine (1.0, -12.0, 500.0);
    juce::AudioBuffer<float> buffer (2, blockSize);
    juce::MidiBuffer midi;

    std::size_t allocations = 0;
    {
        AllocationCounter c;
        int block = 0;
        for (int start = 0; start + blockSize <= signal.size(); start += blockSize, ++block)
        {
            if (block % 10 == 0)
                bypass->setValueNotifyingHost ((block / 10) % 2 == 0 ? 1.0f : 0.0f);
            buffer.copyFrom (0, 0, signal.left.data() + start, blockSize);
            buffer.copyFrom (1, 0, signal.right.data() + start, blockSize);
            p.processBlock (buffer, midi);
        }
        allocations = c.count();
    }
    CHECK (allocations == 0);
}
