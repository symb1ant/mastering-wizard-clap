// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "Parameters.h"
#include "analysis/TonalAnalyser.h"
#include "dsp/MasteringChain.h"
#include "dsp/LoudnessMeter.h"
#include "dsp/TonalBalance.h"
#include "wizard/LearnCompletion.h"
#include "wizard/Suggestions.h"
#include "util/LatestValue.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <atomic>
#include <cstdint>
#include <mutex>
#include <optional>
#include <functional>
#include <thread>

struct LearnedAnalysis
{
    bool valid = false;
    mw::dsp::LoudnessMeter::Snapshot values;
    std::optional<mw::dsp::tonal::BandValues> bandLevelsDb;
};

struct WizardSession
{
    int step = 0;
    bool applied = false;
    int target = 0;
    int appliedRows = 0;
    int totalRows = 0;
    double afterLufs = 0.0;
    double afterTruePeak = 0.0;
    double afterRange = 0.0;
    mw::wizard::Ticks ticks = mw::wizard::allTicked;
    int editorWidth = 0;
    int editorHeight = 0;
};

struct AbMatch
{
    bool available = false;
    double gainDb = 0.0;
    double cappedByDb = 0.0;
    double playsAtLufs = 0.0;
};

class MasteringWizardProcessor final : public juce::AudioProcessor
{
public:
    static constexpr const char* gainParamId = mw::params::outputGain;

    MasteringWizardProcessor();
    ~MasteringWizardProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override;

    const juce::String getName() const override;
    bool acceptsMidi() const override;
    bool producesMidi() const override;
    bool isMidiEffect() const override;
    double getTailLengthSeconds() const override;

    int getNumPrograms() override;
    int getCurrentProgram() override;
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int index, const juce::String& newName) override;

    juce::AudioProcessorParameter* getBypassParameter() const override;

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState& getValueTreeState() noexcept { return apvts; }

    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

    void startLearn();
    bool stopLearn();
    bool pollLearn();
    bool isLearning() const noexcept { return learning.load(); }
    void resetLiveMeter();

    mw::dsp::LoudnessMeter::Snapshot readLiveSnapshot();
    mw::dsp::LoudnessMeter::Snapshot readOutputSnapshot();
    mw::dsp::LoudnessMeter::Snapshot readLearnSnapshot();
    LearnedAnalysis getLearned() const;

    enum class SuggestionRequest
    {
        started,
        busy,
        nothingLearned,
        learnAgain
    };

    struct SuggestionState
    {
        bool busy = false;
        std::uint32_t generation = 0;
        std::optional<mw::wizard::Suggestion> result;
    };

    mw::wizard::Target selectedTarget() const noexcept;
    SuggestionRequest requestSuggestions();
    SuggestionRequest requestRefit (const mw::wizard::Ticks& ticks);
    SuggestionState suggestionState() const;
    bool applySuggestions();
    void applySettings (const mw::dsp::MasteringChain::Settings& settings);
    mw::analysis::TonalSnapshot readTonalSnapshot();
    bool copyLearnCapture (mw::analysis::CapturedAudio& out) const;
    std::optional<mw::dsp::tonal::Report> readLearnTonal();
    std::optional<mw::dsp::tonal::Report> learnedTonal() const;
    std::optional<mw::dsp::tonal::Report> learnedTonal (const mw::dsp::tonal::ReferenceCurve& curve) const;

    WizardSession session() const;
    void setWizardStep (int step);
    void setEditorSize (int width, int height);
    void resetWizard();

    AbMatch abMatch() const;
    void setPlayingA (bool playA);
    bool isPlayingA() const noexcept { return playingA.load(); }
    const mw::dsp::tonal::ReferenceCurve& getReference() const noexcept { return reference; }

private:
    struct LearnSnapshot
    {
        std::uint32_t session = 0;
        mw::dsp::LoudnessMeter::Snapshot values;
    };

    enum Command : std::uint32_t
    {
        startLearnCommand = 1,
        resetLiveCommand = 2
    };

    struct StageParameters
    {
        std::atomic<float>* eqFreq[mw::dsp::Equaliser::numBands] {};
        std::atomic<float>* eqGain[mw::dsp::Equaliser::numBands] {};
        std::atomic<float>* eqBell1Q = nullptr;
        std::atomic<float>* eqBell2Q = nullptr;
        std::atomic<float>* eqBypass = nullptr;
        std::atomic<float>* compThreshold = nullptr;
        std::atomic<float>* compRatio = nullptr;
        std::atomic<float>* compKnee = nullptr;
        std::atomic<float>* compAttack = nullptr;
        std::atomic<float>* compRelease = nullptr;
        std::atomic<float>* compSidechainHpf = nullptr;
        std::atomic<float>* compMakeup = nullptr;
        std::atomic<float>* compBypass = nullptr;
        std::atomic<float>* limDrive = nullptr;
        std::atomic<float>* limCeiling = nullptr;
        std::atomic<float>* limRelease = nullptr;
        std::atomic<float>* limBypass = nullptr;
    };

    mw::dsp::MasteringChain::Settings readChainSettings() const noexcept;
    void handleCommands() noexcept;
    void publishSnapshots() noexcept;
    void refreshTonal() noexcept;
    void processChunk (float* const* channels, int numChannels, int numSamples) noexcept;
    SuggestionRequest startJob (std::function<mw::wizard::Suggestion (const mw::analysis::CapturedAudio&)> job);

    juce::AudioProcessorValueTreeState apvts;
    std::atomic<float>* gainDb = nullptr;

    StageParameters stage;
    mw::dsp::MasteringChain chain;

    std::atomic<float>* bypassParam = nullptr;

    static constexpr int maxChunk = 1024;
    std::array<std::vector<float>, 2> dryRing;
    int dryWritePos = 0;
    int latency = 0;
    int fadeSamples = 960;
    double wetMix = 1.0;
    double dryGain = 1.0;
    std::atomic<bool> playingA { false };
    std::atomic<float> matchGain { 1.0f };

    mw::dsp::LoudnessMeter outputMeter;
    int outputChannels = 2;
    mw::util::LatestValue<mw::dsp::LoudnessMeter::Snapshot> outputSnapshots;
    mw::dsp::LoudnessMeter::Snapshot lastOutput;

    mutable std::mutex sessionMutex;
    WizardSession wizardSession;

    mw::dsp::LoudnessMeter liveMeter;
    mw::dsp::LoudnessMeter learnMeter;
    bool learnActive = false;
    std::uint32_t activeSession = 0;
    int meterChannels = 0;
    int publishInterval = 4800;
    int samplesUntilPublish = 0;

    std::atomic<std::uint32_t> pendingCommands { 0 };
    std::atomic<std::uint32_t> requestedSession { 0 };
    std::atomic<bool> learning { false };

    mw::util::LatestValue<mw::dsp::LoudnessMeter::Snapshot> liveSnapshots;
    mw::util::LatestValue<LearnSnapshot> learnSnapshots;
    mw::dsp::LoudnessMeter::Snapshot lastLive;
    LearnSnapshot lastLearn;
    mw::wizard::LearnCompletion learnCompletion;

    mw::analysis::TonalSnapshot lastTonal;
    mw::dsp::tonal::ReferenceCurve reference;

    mutable std::mutex learnedMutex;
    LearnedAnalysis learned;

    mw::analysis::TonalAnalyser tonalAnalyser;

    mutable std::mutex suggestionMutex;
    std::optional<mw::wizard::Suggestion> suggestion;
    std::optional<mw::wizard::Suggestion> baseSuggestion;
    std::atomic<bool> suggesting { false };
    std::uint32_t suggestionGeneration = 0;
    std::thread suggestionThread;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MasteringWizardProcessor)
};
