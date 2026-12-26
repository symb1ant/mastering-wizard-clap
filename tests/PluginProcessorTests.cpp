// SPDX-License-Identifier: AGPL-3.0-or-later
#include "PluginProcessor.h"
#include "dsp/LoudnessMeter.h"
#include "dsp/PinkNoise.h"
#include "dsp/ReferenceTruePeak.h"
#include "dsp/TestSignals.h"

#include <optional>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <thread>

namespace
{
constexpr double testSampleRate = 48000.0;
constexpr int testBlockSize = 512;

juce::AudioBuffer<float> makeNoise (int channels, int samples)
{
    juce::AudioBuffer<float> buffer (channels, samples);
    juce::Random rng (1234);
    for (int ch = 0; ch < channels; ++ch)
        for (int i = 0; i < samples; ++i)
            buffer.setSample (ch, i, rng.nextFloat() * 2.0f - 1.0f);
    return buffer;
}

void setGainDb (MasteringWizardProcessor& p, float db)
{
    auto* param = p.getValueTreeState().getParameter (MasteringWizardProcessor::gainParamId);
    param->setValueNotifyingHost (param->convertTo0to1 (db));
}
}

TEST_CASE ("Gain parameter exists with 0 dB default", "[processor]")
{
    juce::ScopedJuceInitialiser_GUI init;
    MasteringWizardProcessor p;
    auto* raw = p.getValueTreeState().getRawParameterValue (MasteringWizardProcessor::gainParamId);
    REQUIRE (raw != nullptr);
    CHECK (juce::exactlyEqual (raw->load(), 0.0f));
}

TEST_CASE ("Default settings pass audio through bit-exact after the reported latency", "[processor]")
{
    juce::ScopedJuceInitialiser_GUI init;
    MasteringWizardProcessor p;
    p.prepareToPlay (testSampleRate, testBlockSize);
    const auto latency = p.getLatencySamples();
    REQUIRE (latency > 0);

    constexpr int blocks = 4;
    const auto input = makeNoise (2, blocks * testBlockSize);
    juce::AudioBuffer<float> output (2, blocks * testBlockSize);
    juce::MidiBuffer midi;
    for (int b = 0; b < blocks; ++b)
    {
        juce::AudioBuffer<float> block (2, testBlockSize);
        for (int ch = 0; ch < 2; ++ch)
            block.copyFrom (ch, 0, input, ch, b * testBlockSize, testBlockSize);
        p.processBlock (block, midi);
        for (int ch = 0; ch < 2; ++ch)
            output.copyFrom (ch, b * testBlockSize, block, ch, 0, testBlockSize);
    }

    for (int ch = 0; ch < 2; ++ch)
        for (int i = latency; i < blocks * testBlockSize; ++i)
            REQUIRE (juce::exactlyEqual (output.getSample (ch, i), input.getSample (ch, i - latency)));
}

TEST_CASE ("Output gain of -6 dB settles to the expected linear gain", "[processor]")
{
    juce::ScopedJuceInitialiser_GUI init;
    MasteringWizardProcessor p;
    p.prepareToPlay (testSampleRate, testBlockSize);
    setGainDb (p, -6.0f);

    juce::MidiBuffer midi;
    auto ones = juce::AudioBuffer<float> (2, testBlockSize);
    for (int block = 0; block < 10; ++block)
    {
        for (int ch = 0; ch < 2; ++ch)
            juce::FloatVectorOperations::fill (ones.getWritePointer (ch), 1.0f, testBlockSize);
        p.processBlock (ones, midi);
    }

    const auto expected = juce::Decibels::decibelsToGain (-6.0f);
    CHECK (ones.getSample (0, 0) == Catch::Approx (expected).epsilon (1.0e-4));
    CHECK (ones.getSample (1, testBlockSize - 1) == Catch::Approx (expected).epsilon (1.0e-4));
}

TEST_CASE ("Output gain cannot go above 0 dB", "[processor]")
{
    juce::ScopedJuceInitialiser_GUI init;
    MasteringWizardProcessor p;
    auto* param = p.getValueTreeState().getParameter (MasteringWizardProcessor::gainParamId);
    param->setValueNotifyingHost (param->convertTo0to1 (6.0f));
    CHECK (juce::exactlyEqual (p.getValueTreeState().getRawParameterValue (MasteringWizardProcessor::gainParamId)->load(), 0.0f));
}

TEST_CASE ("Reported latency matches the limiter and stays fixed when stages toggle", "[processor][chain]")
{
    juce::ScopedJuceInitialiser_GUI init;
    MasteringWizardProcessor p;
    p.prepareToPlay (testSampleRate, testBlockSize);
    const auto latency = p.getLatencySamples();

    mw::dsp::TruePeakLimiter reference;
    reference.prepare (testSampleRate, 2);
    CHECK (latency == reference.latencySamples());

    for (const auto* id : { mw::params::limBypass, mw::params::compBypass, mw::params::eqBypass })
    {
        auto* param = p.getValueTreeState().getParameter (id);
        param->setValueNotifyingHost (param->getValue() > 0.5f ? 0.0f : 1.0f);
    }
    p.prepareToPlay (testSampleRate, testBlockSize);
    CHECK (p.getLatencySamples() == latency);
}

TEST_CASE ("Enabled chain keeps output under the limiter ceiling", "[processor][chain]")
{
    juce::ScopedJuceInitialiser_GUI init;
    MasteringWizardProcessor p;
    const auto set = [&p] (const char* id, float value)
    {
        auto* param = p.getValueTreeState().getParameter (id);
        param->setValueNotifyingHost (param->convertTo0to1 (value));
    };
    set (mw::params::eqLowGain, 4.0f);
    set (mw::params::eqBell2Gain, 3.0f);
    set (mw::params::compBypass, 0.0f);
    set (mw::params::compThreshold, -24.0f);
    set (mw::params::compMakeup, 4.0f);
    set (mw::params::limBypass, 0.0f);
    set (mw::params::limDrive, 10.0f);
    set (mw::params::limCeiling, -1.0f);
    p.prepareToPlay (testSampleRate, testBlockSize);

    mw::test::StereoSignal signal;
    mw::dsp::PinkNoise left (5), right (6);
    for (int i = 0; i < 48000 * 5; ++i)
    {
        signal.left.push_back (2.0f * left.nextSample());
        signal.right.push_back (2.0f * right.nextSample());
    }

    juce::AudioBuffer<float> buffer (2, testBlockSize);
    juce::MidiBuffer midi;
    std::vector<float> outLeft, outRight;
    for (int start = 0; start + testBlockSize <= signal.size(); start += testBlockSize)
    {
        buffer.copyFrom (0, 0, signal.left.data() + start, testBlockSize);
        buffer.copyFrom (1, 0, signal.right.data() + start, testBlockSize);
        p.processBlock (buffer, midi);
        outLeft.insert (outLeft.end(), buffer.getReadPointer (0), buffer.getReadPointer (0) + testBlockSize);
        outRight.insert (outRight.end(), buffer.getReadPointer (1), buffer.getReadPointer (1) + testBlockSize);
    }

    const mw::dsp::ReferenceTruePeak reference;
    const float* channels[] = { outLeft.data(), outRight.data() };
    const auto measured = reference.peakDbtp (channels, 2, static_cast<int> (outLeft.size()));
    INFO ("measured " << measured << " dBTP");
    CHECK (measured <= -1.0);
    CHECK (measured > -2.0);
}

TEST_CASE ("State round-trips gain value", "[processor]")
{
    juce::ScopedJuceInitialiser_GUI init;
    MasteringWizardProcessor source;
    setGainDb (source, -3.5f);

    juce::MemoryBlock state;
    source.getStateInformation (state);

    MasteringWizardProcessor dest;
    dest.setStateInformation (state.getData(), static_cast<int> (state.getSize()));

    const auto* raw = dest.getValueTreeState().getRawParameterValue (MasteringWizardProcessor::gainParamId);
    CHECK (raw->load() == Catch::Approx (-3.5f).margin (0.01f));
}

namespace
{
void run (MasteringWizardProcessor& p, const mw::test::StereoSignal& signal, int blockSize = 512)
{
    juce::AudioBuffer<float> buffer (2, blockSize);
    juce::MidiBuffer midi;
    for (int start = 0; start < signal.size(); start += blockSize)
    {
        const auto n = std::min (blockSize, signal.size() - start);
        buffer.setSize (2, n, false, false, true);
        buffer.copyFrom (0, 0, signal.left.data() + start, n);
        buffer.copyFrom (1, 0, signal.right.data() + start, n);
        p.processBlock (buffer, midi);
    }
}

LearnedAnalysis learnCase1 (MasteringWizardProcessor& p)
{
    p.startLearn();
    run (p, mw::test::ebu3341::case1());
    REQUIRE (p.stopLearn());
    return p.getLearned();
}
}

TEST_CASE ("Learn stops on its own once the mix has settled", "[processor][learn]")
{
    juce::ScopedJuceInitialiser_GUI init;
    MasteringWizardProcessor p;
    p.prepareToPlay (testSampleRate, testBlockSize);

    p.startLearn();
    mw::test::StereoSignal opening;
    opening.appendSine (5.0, -12.0);
    run (p, opening);
    CHECK_FALSE (p.pollLearn());
    CHECK (p.isLearning());

    mw::test::StereoSignal rest;
    rest.appendSine (20.0, -12.0);
    run (p, rest);
    CHECK (p.pollLearn());
    CHECK_FALSE (p.isLearning());

    const auto learned = p.getLearned();
    REQUIRE (learned.valid);
    CHECK (learned.values.seconds >= 20.0);
}

TEST_CASE ("Learn captures loudness of the played section", "[processor][learn]")
{
    juce::ScopedJuceInitialiser_GUI init;
    MasteringWizardProcessor p;
    p.prepareToPlay (testSampleRate, testBlockSize);

    mw::test::StereoSignal before;
    before.appendSine (5.0, -10.0);
    run (p, before);

    CHECK_FALSE (p.isLearning());
    p.startLearn();
    CHECK (p.isLearning());
    run (p, mw::test::ebu3341::case1());
    REQUIRE (p.stopLearn());
    CHECK_FALSE (p.isLearning());

    const auto learned = p.getLearned();
    REQUIRE (learned.valid);
    CHECK (learned.values.integrated == Catch::Approx (-23.0).margin (0.1));
    CHECK (learned.values.shortTermMax == Catch::Approx (-23.0).margin (0.1));
    CHECK (learned.values.momentaryMax == Catch::Approx (-23.0).margin (0.1));
    CHECK (learned.values.truePeak == Catch::Approx (-23.0).margin (0.1));
    CHECK (learned.values.seconds == Catch::Approx (20.0).margin (0.11));
}

TEST_CASE ("Learn measures input before gain", "[processor][learn]")
{
    juce::ScopedJuceInitialiser_GUI init;
    MasteringWizardProcessor p;
    p.prepareToPlay (testSampleRate, testBlockSize);
    setGainDb (p, -12.0f);
    CHECK (learnCase1 (p).values.integrated == Catch::Approx (-23.0).margin (0.1));
}

TEST_CASE ("Stopping before any audio keeps previous learned values", "[processor][learn]")
{
    juce::ScopedJuceInitialiser_GUI init;
    MasteringWizardProcessor p;
    p.prepareToPlay (testSampleRate, testBlockSize);
    learnCase1 (p);

    p.startLearn();
    CHECK_FALSE (p.stopLearn());
    const auto learned = p.getLearned();
    REQUIRE (learned.valid);
    CHECK (learned.values.integrated == Catch::Approx (-23.0).margin (0.1));
}

TEST_CASE ("Stop without Start does nothing", "[processor][learn]")
{
    juce::ScopedJuceInitialiser_GUI init;
    MasteringWizardProcessor p;
    p.prepareToPlay (testSampleRate, testBlockSize);
    CHECK_FALSE (p.stopLearn());
    CHECK_FALSE (p.getLearned().valid);
}

TEST_CASE ("Live meter follows input and can be reset", "[processor][live]")
{
    juce::ScopedJuceInitialiser_GUI init;
    MasteringWizardProcessor p;
    p.prepareToPlay (testSampleRate, testBlockSize);

    run (p, mw::test::ebu3341::case1());
    auto live = p.readLiveSnapshot();
    CHECK (live.integrated == Catch::Approx (-23.0).margin (0.1));
    CHECK (live.momentary == Catch::Approx (-23.0).margin (0.1));

    p.resetLiveMeter();
    mw::test::StereoSignal quiet;
    quiet.appendSine (1.0, -40.0);
    run (p, quiet);
    live = p.readLiveSnapshot();
    CHECK (live.integrated == Catch::Approx (-40.0).margin (0.2));
    CHECK (live.seconds == Catch::Approx (1.0).margin (0.11));
}

TEST_CASE ("Learn snapshot shows progress while learning", "[processor][learn]")
{
    juce::ScopedJuceInitialiser_GUI init;
    MasteringWizardProcessor p;
    p.prepareToPlay (testSampleRate, testBlockSize);

    CHECK (std::isinf (p.readLearnSnapshot().integrated));
    p.startLearn();
    run (p, mw::test::ebu3341::case2());
    CHECK (p.readLearnSnapshot().integrated == Catch::Approx (-33.0).margin (0.1));
}

TEST_CASE ("Learned values round-trip through plugin state", "[processor][state]")
{
    juce::ScopedJuceInitialiser_GUI init;
    MasteringWizardProcessor source;
    source.prepareToPlay (testSampleRate, testBlockSize);
    setGainDb (source, -2.5f);
    const auto original = learnCase1 (source);

    juce::MemoryBlock state;
    source.getStateInformation (state);

    MasteringWizardProcessor dest;
    dest.setStateInformation (state.getData(), static_cast<int> (state.getSize()));

    const auto restored = dest.getLearned();
    REQUIRE (restored.valid);
    CHECK (restored.values.integrated == Catch::Approx (original.values.integrated));
    CHECK (restored.values.shortTermMax == Catch::Approx (original.values.shortTermMax));
    CHECK (restored.values.momentaryMax == Catch::Approx (original.values.momentaryMax));
    CHECK (restored.values.range == Catch::Approx (original.values.range));
    CHECK (restored.values.truePeak == Catch::Approx (original.values.truePeak));
    CHECK (restored.values.seconds == Catch::Approx (original.values.seconds));
    CHECK (dest.getValueTreeState().getRawParameterValue (MasteringWizardProcessor::gainParamId)->load() == Catch::Approx (-2.5f).margin (0.01f));

    juce::MemoryBlock resaved;
    dest.getStateInformation (resaved);
    CHECK (resaved == state);
}

TEST_CASE ("Loading state without learned values clears them", "[processor][state]")
{
    juce::ScopedJuceInitialiser_GUI init;
    MasteringWizardProcessor empty;
    juce::MemoryBlock state;
    empty.getStateInformation (state);

    MasteringWizardProcessor p;
    p.prepareToPlay (testSampleRate, testBlockSize);
    learnCase1 (p);
    REQUIRE (p.getLearned().valid);

    p.setStateInformation (state.getData(), static_cast<int> (state.getSize()));
    CHECK_FALSE (p.getLearned().valid);
}

namespace
{
mw::test::StereoSignal pinkSignal (double seconds, std::uint64_t seed = 31)
{
    mw::test::StereoSignal signal;
    mw::dsp::PinkNoise left (seed), right (seed + 1);
    const auto count = static_cast<size_t> (seconds * signal.sampleRate);
    for (size_t i = 0; i < count; ++i)
    {
        signal.left.push_back (left.nextSample());
        signal.right.push_back (right.nextSample());
    }
    return signal;
}

void runPaced (MasteringWizardProcessor& p, const mw::test::StereoSignal& signal)
{
    constexpr int chunk = 48000;
    for (int start = 0; start < signal.size(); start += chunk)
    {
        mw::test::StereoSignal part;
        const auto end = std::min (signal.size(), start + chunk);
        part.left.assign (signal.left.begin() + start, signal.left.begin() + end);
        part.right.assign (signal.right.begin() + start, signal.right.begin() + end);
        run (p, part);
        std::this_thread::sleep_for (std::chrono::milliseconds (40));
    }
}

mw::analysis::TonalSnapshot waitForTonal (MasteringWizardProcessor& p)
{
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds (2);
    auto previous = p.readTonalSnapshot();
    while (std::chrono::steady_clock::now() < deadline)
    {
        std::this_thread::sleep_for (std::chrono::milliseconds (60));
        const auto current = p.readTonalSnapshot();
        if (current.frames > 0 && current.frames == previous.frames)
            return current;
        previous = current;
    }
    return previous;
}
}

TEST_CASE ("Learn on pink noise stores flat tonal balance", "[processor][tonal]")
{
    juce::ScopedJuceInitialiser_GUI init;
    MasteringWizardProcessor p;
    p.prepareToPlay (testSampleRate, testBlockSize);

    p.startLearn();
    runPaced (p, pinkSignal (20.0));
    const auto snapshot = waitForTonal (p);
    CHECK (snapshot.dropped == 0);
    CHECK (snapshot.frames > 200);

    const auto live = p.readLearnTonal();
    REQUIRE (live.has_value());

    REQUIRE (p.stopLearn());
    const auto learned = p.getLearned();
    REQUIRE (learned.bandLevelsDb.has_value());

    const auto report = p.learnedTonal();
    REQUIRE (report.has_value());
    for (size_t b = 0; b < mw::dsp::tonal::numBands; ++b)
    {
        INFO (mw::dsp::tonal::bands[b].name);
        CHECK (std::abs (report->differenceDb[b]) < 1.0);
    }
    CHECK (std::abs (report->tiltDbPerOctave) < 0.3);
}

TEST_CASE ("A new Learn session does not include audio from the previous one", "[processor][tonal]")
{
    juce::ScopedJuceInitialiser_GUI init;
    MasteringWizardProcessor p;
    p.prepareToPlay (testSampleRate, testBlockSize);

    mw::test::StereoSignal lowSine;
    lowSine.appendSine (2.0, -6.0, 100.0);

    p.startLearn();
    run (p, lowSine);
    p.stopLearn();

    p.startLearn();
    runPaced (p, pinkSignal (10.0, 77));
    waitForTonal (p);
    const auto report = p.readLearnTonal();
    REQUIRE (report.has_value());
    CHECK (std::abs (report->differenceDb[1]) < 1.0);
    p.stopLearn();
}

TEST_CASE ("Tonal levels round-trip through plugin state", "[processor][tonal][state]")
{
    juce::ScopedJuceInitialiser_GUI init;
    MasteringWizardProcessor source;
    source.prepareToPlay (testSampleRate, testBlockSize);
    source.startLearn();
    runPaced (source, pinkSignal (5.0));
    waitForTonal (source);
    REQUIRE (source.stopLearn());
    const auto original = source.getLearned();
    REQUIRE (original.bandLevelsDb.has_value());

    juce::MemoryBlock state;
    source.getStateInformation (state);
    MasteringWizardProcessor dest;
    dest.setStateInformation (state.getData(), static_cast<int> (state.getSize()));

    const auto restored = dest.getLearned();
    REQUIRE (restored.bandLevelsDb.has_value());
    for (size_t b = 0; b < mw::dsp::tonal::numBands; ++b)
        CHECK ((*restored.bandLevelsDb)[b] == Catch::Approx ((*original.bandLevelsDb)[b]));
}

TEST_CASE ("State saved before tonal analysis still loads", "[processor][tonal][state]")
{
    juce::ScopedJuceInitialiser_GUI init;
    const juce::String oldState = R"(<MasteringWizard><PARAM id="gain" value="1.5"/>)"
                                  R"(<Learned integrated="-14.2" shortTermMax="-11.0" momentaryMax="-9.5" range="5.1" truePeak="-0.8" seconds="42.0"/>)"
                                  R"(</MasteringWizard>)";
    const auto xml = juce::parseXML (oldState);
    REQUIRE (xml != nullptr);
    juce::MemoryBlock state;
    juce::AudioProcessor::copyXmlToBinary (*xml, state);

    MasteringWizardProcessor p;
    p.setStateInformation (state.getData(), static_cast<int> (state.getSize()));
    const auto learned = p.getLearned();
    REQUIRE (learned.valid);
    CHECK (learned.values.integrated == Catch::Approx (-14.2));
    CHECK_FALSE (learned.bandLevelsDb.has_value());
    CHECK_FALSE (p.learnedTonal().has_value());
}

namespace
{
std::optional<mw::wizard::Suggestion> waitForSuggestion (MasteringWizardProcessor& p)
{
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds (60);
    while (std::chrono::steady_clock::now() < deadline)
    {
        const auto state = p.suggestionState();
        if (! state.busy && state.result)
            return state.result;
        std::this_thread::sleep_for (std::chrono::milliseconds (50));
    }
    return std::nullopt;
}
}

TEST_CASE ("Suggestions need a Learn first", "[processor][wizard]")
{
    juce::ScopedJuceInitialiser_GUI init;
    MasteringWizardProcessor p;
    p.prepareToPlay (testSampleRate, testBlockSize);
    CHECK (p.requestSuggestions() == MasteringWizardProcessor::SuggestionRequest::nothingLearned);
    CHECK_FALSE (p.applySuggestions());
}

TEST_CASE ("Learned values loaded from a project need a fresh Learn to suggest", "[processor][wizard]")
{
    juce::ScopedJuceInitialiser_GUI init;
    MasteringWizardProcessor source;
    source.prepareToPlay (testSampleRate, testBlockSize);
    learnCase1 (source);
    juce::MemoryBlock state;
    source.getStateInformation (state);

    MasteringWizardProcessor reopened;
    reopened.setStateInformation (state.getData(), static_cast<int> (state.getSize()));
    reopened.prepareToPlay (testSampleRate, testBlockSize);
    REQUIRE (reopened.getLearned().valid);
    CHECK (reopened.requestSuggestions() == MasteringWizardProcessor::SuggestionRequest::learnAgain);
}

TEST_CASE ("Suggest and apply sets every stage for the chosen target", "[processor][wizard]")
{
    juce::ScopedJuceInitialiser_GUI init;
    MasteringWizardProcessor p;
    p.prepareToPlay (testSampleRate, testBlockSize);
    auto& state = p.getValueTreeState();
    auto* target = state.getParameter (mw::params::wizardTarget);
    target->setValueNotifyingHost (target->convertTo0to1 (static_cast<float> (mw::wizard::Target::loud)));
    REQUIRE (p.selectedTarget() == mw::wizard::Target::loud);

    p.startLearn();
    runPaced (p, pinkSignal (8.0));
    waitForTonal (p);
    REQUIRE (p.stopLearn());

    REQUIRE (p.requestSuggestions() == MasteringWizardProcessor::SuggestionRequest::started);
    const auto suggestion = waitForSuggestion (p);
    REQUIRE (suggestion.has_value());
    CHECK (suggestion->target == mw::wizard::Target::loud);
    CHECK (suggestion->explanations.size() == 6);
    CHECK (suggestion->fit.resultLufs == Catch::Approx (-9.0).margin (0.1));

    REQUIRE (p.applySuggestions());
    const auto value = [&state] (const char* id) { return state.getRawParameterValue (id)->load(); };
    CHECK (value (mw::params::limBypass) < 0.5f);
    CHECK (value (mw::params::compBypass) < 0.5f);
    CHECK (value (mw::params::limCeiling) == Catch::Approx (-0.3f).margin (0.01f));
    CHECK (value (mw::params::limDrive) == Catch::Approx (suggestion->fit.driveDb).margin (0.01));
    CHECK (value (mw::params::compRatio) == Catch::Approx (suggestion->settings.compressor.ratio).margin (0.01));
    CHECK (value (mw::params::eqBell1Freq) == Catch::Approx (450.0f).margin (0.5f));
}

TEST_CASE ("Each finished suggestion gets a new generation number", "[processor][wizard]")
{
    juce::ScopedJuceInitialiser_GUI init;
    MasteringWizardProcessor p;
    p.prepareToPlay (testSampleRate, testBlockSize);
    CHECK (p.suggestionState().generation == 0);

    p.startLearn();
    runPaced (p, pinkSignal (2.0));
    waitForTonal (p);
    REQUIRE (p.stopLearn());

    REQUIRE (p.requestSuggestions() == MasteringWizardProcessor::SuggestionRequest::started);
    REQUIRE (waitForSuggestion (p).has_value());
    const auto first = p.suggestionState().generation;
    CHECK (first == 1);

    REQUIRE (p.requestSuggestions() == MasteringWizardProcessor::SuggestionRequest::started);
    REQUIRE (waitForSuggestion (p).has_value());
    CHECK (p.suggestionState().generation == first + 1);
}

namespace
{
struct Rendered
{
    std::vector<float> left;
    std::vector<float> right;

    double integrated (int skip = 0) const
    {
        mw::dsp::LoudnessMeter meter;
        meter.prepare (testSampleRate, 2);
        const float* channels[] = { left.data() + skip, right.data() + skip };
        meter.process (channels, static_cast<int> (left.size()) - skip);
        return meter.integratedLufs();
    }
};

Rendered render (MasteringWizardProcessor& p, const mw::test::StereoSignal& signal)
{
    Rendered out;
    juce::AudioBuffer<float> buffer (2, testBlockSize);
    juce::MidiBuffer midi;
    for (int start = 0; start + testBlockSize <= signal.size(); start += testBlockSize)
    {
        buffer.copyFrom (0, 0, signal.left.data() + start, testBlockSize);
        buffer.copyFrom (1, 0, signal.right.data() + start, testBlockSize);
        p.processBlock (buffer, midi);
        out.left.insert (out.left.end(), buffer.getReadPointer (0), buffer.getReadPointer (0) + testBlockSize);
        out.right.insert (out.right.end(), buffer.getReadPointer (1), buffer.getReadPointer (1) + testBlockSize);
    }
    return out;
}

void learnSuggestApply (MasteringWizardProcessor& p, const mw::test::StereoSignal& signal)
{
    p.startLearn();
    runPaced (p, signal);
    waitForTonal (p);
    REQUIRE (p.stopLearn());
    REQUIRE (p.requestSuggestions() == MasteringWizardProcessor::SuggestionRequest::started);
    REQUIRE (waitForSuggestion (p).has_value());
    REQUIRE (p.applySuggestions());
}

void setParam (MasteringWizardProcessor& p, const char* id, float value)
{
    auto* param = p.getValueTreeState().getParameter (id);
    param->setValueNotifyingHost (param->convertTo0to1 (value));
}
}

TEST_CASE ("Bypass plays the dry signal delayed by the same latency", "[processor][bypass]")
{
    juce::ScopedJuceInitialiser_GUI init;
    MasteringWizardProcessor p;
    setParam (p, mw::params::limBypass, 0.0f);
    setParam (p, mw::params::limDrive, 12.0f);
    setParam (p, mw::params::bypass, 1.0f);
    p.prepareToPlay (testSampleRate, testBlockSize);
    const auto latency = p.getLatencySamples();
    REQUIRE (p.getBypassParameter() == p.getValueTreeState().getParameter (mw::params::bypass));

    const auto signal = pinkSignal (1.0);
    const auto out = render (p, signal);
    for (size_t i = static_cast<size_t> (latency); i < out.left.size(); ++i)
        REQUIRE (juce::exactlyEqual (out.left[i], signal.left[i - static_cast<size_t> (latency)]));

    setParam (p, mw::params::bypass, 0.0f);
    p.prepareToPlay (testSampleRate, testBlockSize);
    CHECK (p.getLatencySamples() == latency);
}

TEST_CASE ("A/B plays both sides at the same loudness", "[processor][ab]")
{
    juce::ScopedJuceInitialiser_GUI init;
    MasteringWizardProcessor p;
    p.prepareToPlay (testSampleRate, testBlockSize);
    const auto signal = pinkSignal (8.0, 91);
    learnSuggestApply (p, signal);

    const auto match = p.abMatch();
    REQUIRE (match.available);
    CHECK (match.cappedByDb == Catch::Approx (0.0));

    const auto b = render (p, signal).integrated (4800);
    p.setPlayingA (true);
    CHECK (p.isPlayingA());
    const auto a = render (p, signal).integrated (4800);
    INFO ("A " << a << " LUFS, B " << b << " LUFS, match gain " << match.gainDb << " dB");
    CHECK (a == Catch::Approx (b).margin (0.2));
    CHECK (b == Catch::Approx (-14.0).margin (0.3));

    p.setPlayingA (false);
    CHECK_FALSE (p.isPlayingA());
}

TEST_CASE ("A/B never boosts A past -1 dBTP", "[processor][ab]")
{
    juce::ScopedJuceInitialiser_GUI init;
    MasteringWizardProcessor p;
    p.prepareToPlay (testSampleRate, testBlockSize);
    auto signal = pinkSignal (8.0, 17);
    for (auto* channel : { &signal.left, &signal.right })
    {
        for (auto& v : *channel)
            v *= 0.3f;
        for (size_t i = 24000; i < channel->size(); i += 48000)
            (*channel)[i] = 0.9f;
    }
    learnSuggestApply (p, signal);

    const auto match = p.abMatch();
    const auto learned = p.getLearned();
    REQUIRE (match.available);
    CHECK (match.cappedByDb > 0.0);
    CHECK (learned.values.truePeak + match.gainDb == Catch::Approx (-1.0).margin (1.0e-6));
}

TEST_CASE ("Unticking a row re-fits and Apply records the session", "[processor][wizard]")
{
    juce::ScopedJuceInitialiser_GUI init;
    MasteringWizardProcessor p;
    p.prepareToPlay (testSampleRate, testBlockSize);
    p.startLearn();
    runPaced (p, pinkSignal (6.0));
    waitForTonal (p);
    REQUIRE (p.stopLearn());
    REQUIRE (p.requestSuggestions() == MasteringWizardProcessor::SuggestionRequest::started);
    const auto first = waitForSuggestion (p);
    REQUIRE (first.has_value());

    auto ticks = mw::wizard::allTicked;
    ticks[static_cast<size_t> (mw::wizard::RowKind::compressor)] = false;
    REQUIRE (p.requestRefit (ticks) == MasteringWizardProcessor::SuggestionRequest::started);
    std::this_thread::sleep_for (std::chrono::milliseconds (20));
    const auto refit = waitForSuggestion (p);
    REQUIRE (refit.has_value());
    CHECK (refit->settings.compressorBypass);
    CHECK (refit->fit.resultLufs == Catch::Approx (-14.0).margin (0.1));

    REQUIRE (p.applySuggestions());
    const auto s = p.session();
    CHECK (s.applied);
    CHECK (s.appliedRows == static_cast<int> (refit->rows.size()) - 1);
    CHECK (s.totalRows == static_cast<int> (refit->rows.size()));
    CHECK_FALSE (s.ticks[static_cast<size_t> (mw::wizard::RowKind::compressor)]);
    CHECK (s.afterLufs == Catch::Approx (refit->fit.resultLufs));
    CHECK (p.getValueTreeState().getRawParameterValue (mw::params::compBypass)->load() > 0.5f);
}

TEST_CASE ("Full state round-trip: every parameter, learned values and wizard session", "[processor][state]")
{
    juce::ScopedJuceInitialiser_GUI init;
    MasteringWizardProcessor source;
    source.prepareToPlay (testSampleRate, testBlockSize);
    learnSuggestApply (source, pinkSignal (4.0));
    source.setWizardStep (3);
    source.setEditorSize (1200, 800);

    juce::Random rng (4242);
    for (auto* param : source.getParameters())
        param->setValueNotifyingHost (rng.nextFloat());

    juce::MemoryBlock state;
    source.getStateInformation (state);
    MasteringWizardProcessor dest;
    dest.setStateInformation (state.getData(), static_cast<int> (state.getSize()));

    const auto& sourceParams = source.getParameters();
    const auto& destParams = dest.getParameters();
    REQUIRE (sourceParams.size() == destParams.size());
    for (int i = 0; i < sourceParams.size(); ++i)
    {
        INFO (sourceParams[i]->getName (64));
        if (sourceParams[i]->isDiscrete() || sourceParams[i]->isBoolean())
            CHECK (destParams[i]->getCurrentValueAsText() == sourceParams[i]->getCurrentValueAsText());
        else
            CHECK (destParams[i]->getValue() == Catch::Approx (sourceParams[i]->getValue()).margin (1.0e-6));
    }

    const auto a = source.getLearned();
    const auto b = dest.getLearned();
    REQUIRE (b.valid);
    CHECK (b.values.integrated == Catch::Approx (a.values.integrated));
    CHECK (b.values.truePeak == Catch::Approx (a.values.truePeak));
    CHECK (b.values.range == Catch::Approx (a.values.range));
    REQUIRE (b.bandLevelsDb.has_value());
    for (size_t i = 0; i < b.bandLevelsDb->size(); ++i)
        CHECK ((*b.bandLevelsDb)[i] == Catch::Approx ((*a.bandLevelsDb)[i]));

    const auto sa = source.session();
    const auto sb = dest.session();
    CHECK (sb.step == 3);
    CHECK (sb.applied == sa.applied);
    CHECK (sb.target == sa.target);
    CHECK (sb.appliedRows == sa.appliedRows);
    CHECK (sb.totalRows == sa.totalRows);
    CHECK (sb.afterLufs == Catch::Approx (sa.afterLufs));
    CHECK (sb.afterTruePeak == Catch::Approx (sa.afterTruePeak));
    CHECK (sb.afterRange == Catch::Approx (sa.afterRange));
    CHECK (sb.ticks == sa.ticks);
    CHECK (sb.editorWidth == 1200);
    CHECK (sb.editorHeight == 800);
}
