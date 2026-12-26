// SPDX-License-Identifier: AGPL-3.0-or-later
#include "PluginProcessor.h"
#include "PluginEditor.h"

#include <cmath>
#include <limits>

namespace
{
const juce::Identifier learnedTag { "Learned" };

struct LearnedField
{
    const char* name;
    double mw::dsp::LoudnessMeter::Snapshot::* member;
};

constexpr LearnedField learnedFields[] = {
    { "integrated", &mw::dsp::LoudnessMeter::Snapshot::integrated },
    { "shortTermMax", &mw::dsp::LoudnessMeter::Snapshot::shortTermMax },
    { "momentaryMax", &mw::dsp::LoudnessMeter::Snapshot::momentaryMax },
    { "range", &mw::dsp::LoudnessMeter::Snapshot::range },
    { "truePeak", &mw::dsp::LoudnessMeter::Snapshot::truePeak },
    { "seconds", &mw::dsp::LoudnessMeter::Snapshot::seconds },
};

juce::String bandAttribute (size_t band)
{
    return "band" + juce::String (static_cast<int> (band));
}

std::unique_ptr<juce::XmlElement> learnedToXml (const LearnedAnalysis& learned)
{
    auto element = std::make_unique<juce::XmlElement> (learnedTag);
    for (const auto& field : learnedFields)
    {
        const auto value = learned.values.*(field.member);
        if (std::isfinite (value))
            element->setAttribute (field.name, value);
    }
    if (learned.bandLevelsDb)
        for (size_t b = 0; b < mw::dsp::tonal::numBands; ++b)
            element->setAttribute (bandAttribute (b), (*learned.bandLevelsDb)[b]);
    return element;
}

LearnedAnalysis learnedFromXml (const juce::XmlElement& element)
{
    LearnedAnalysis learned;
    for (const auto& field : learnedFields)
        if (element.hasAttribute (field.name))
            learned.values.*(field.member) = element.getDoubleAttribute (field.name);
    learned.valid = std::isfinite (learned.values.integrated);

    mw::dsp::tonal::BandValues bands {};
    bool allBands = true;
    for (size_t b = 0; b < mw::dsp::tonal::numBands; ++b)
    {
        allBands = allBands && element.hasAttribute (bandAttribute (b));
        bands[b] = element.getDoubleAttribute (bandAttribute (b));
    }
    if (allBands)
        learned.bandLevelsDb = bands;
    return learned;
}
}

namespace
{
const juce::Identifier wizardTag { "Wizard" };

std::unique_ptr<juce::XmlElement> sessionToXml (const WizardSession& s)
{
    auto element = std::make_unique<juce::XmlElement> (wizardTag);
    element->setAttribute ("step", s.step);
    element->setAttribute ("applied", s.applied);
    element->setAttribute ("target", s.target);
    element->setAttribute ("appliedRows", s.appliedRows);
    element->setAttribute ("totalRows", s.totalRows);
    if (std::isfinite (s.afterLufs))
        element->setAttribute ("afterLufs", s.afterLufs);
    if (std::isfinite (s.afterTruePeak))
        element->setAttribute ("afterTruePeak", s.afterTruePeak);
    if (std::isfinite (s.afterRange))
        element->setAttribute ("afterRange", s.afterRange);
    juce::String ticks;
    for (auto t : s.ticks)
        ticks << (t ? "1" : "0");
    element->setAttribute ("ticks", ticks);
    element->setAttribute ("editorWidth", s.editorWidth);
    element->setAttribute ("editorHeight", s.editorHeight);
    return element;
}

WizardSession sessionFromXml (const juce::XmlElement& e)
{
    WizardSession s;
    s.step = juce::jlimit (0, 3, e.getIntAttribute ("step"));
    s.applied = e.getBoolAttribute ("applied");
    s.target = e.getIntAttribute ("target");
    s.appliedRows = e.getIntAttribute ("appliedRows");
    s.totalRows = e.getIntAttribute ("totalRows");
    const auto ninf = -std::numeric_limits<double>::infinity();
    s.afterLufs = e.hasAttribute ("afterLufs") ? e.getDoubleAttribute ("afterLufs") : ninf;
    s.afterTruePeak = e.hasAttribute ("afterTruePeak") ? e.getDoubleAttribute ("afterTruePeak") : ninf;
    s.afterRange = e.getDoubleAttribute ("afterRange");
    const auto ticks = e.getStringAttribute ("ticks");
    for (size_t i = 0; i < s.ticks.size(); ++i)
        s.ticks[i] = static_cast<int> (i) >= ticks.length() || ticks[static_cast<int> (i)] != '0';
    s.editorWidth = e.getIntAttribute ("editorWidth");
    s.editorHeight = e.getIntAttribute ("editorHeight");
    return s;
}
}

MasteringWizardProcessor::MasteringWizardProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "MasteringWizard", createParameterLayout())
{
    gainDb = apvts.getRawParameterValue (gainParamId);

    namespace p = mw::params;
    const auto raw = [this] (const char* id) { return apvts.getRawParameterValue (id); };
    stage.eqFreq[mw::dsp::Equaliser::lowShelf] = raw (p::eqLowFreq);
    stage.eqFreq[mw::dsp::Equaliser::bell1] = raw (p::eqBell1Freq);
    stage.eqFreq[mw::dsp::Equaliser::bell2] = raw (p::eqBell2Freq);
    stage.eqFreq[mw::dsp::Equaliser::highShelf] = raw (p::eqHighFreq);
    stage.eqGain[mw::dsp::Equaliser::lowShelf] = raw (p::eqLowGain);
    stage.eqGain[mw::dsp::Equaliser::bell1] = raw (p::eqBell1Gain);
    stage.eqGain[mw::dsp::Equaliser::bell2] = raw (p::eqBell2Gain);
    stage.eqGain[mw::dsp::Equaliser::highShelf] = raw (p::eqHighGain);
    stage.eqBell1Q = raw (p::eqBell1Q);
    stage.eqBell2Q = raw (p::eqBell2Q);
    stage.eqBypass = raw (p::eqBypass);
    stage.compThreshold = raw (p::compThreshold);
    stage.compRatio = raw (p::compRatio);
    stage.compKnee = raw (p::compKnee);
    stage.compAttack = raw (p::compAttack);
    stage.compRelease = raw (p::compRelease);
    stage.compSidechainHpf = raw (p::compSidechainHpf);
    stage.compMakeup = raw (p::compMakeup);
    stage.compBypass = raw (p::compBypass);
    stage.limDrive = raw (p::limDrive);
    stage.limCeiling = raw (p::limCeiling);
    stage.limRelease = raw (p::limRelease);
    stage.limBypass = raw (p::limBypass);
    bypassParam = raw (p::bypass);
}

MasteringWizardProcessor::~MasteringWizardProcessor()
{
    if (suggestionThread.joinable())
        suggestionThread.join();
}

mw::wizard::Target MasteringWizardProcessor::selectedTarget() const noexcept
{
    const auto index = juce::jlimit (0, static_cast<int> (mw::wizard::targets.size()) - 1,
                                     juce::roundToInt (apvts.getRawParameterValue (mw::params::wizardTarget)->load()));
    return mw::wizard::targets[static_cast<size_t> (index)].id;
}

MasteringWizardProcessor::SuggestionRequest MasteringWizardProcessor::startJob (
    std::function<mw::wizard::Suggestion (const mw::analysis::CapturedAudio&)> job)
{
    if (suggesting.load())
        return SuggestionRequest::busy;
    if (! getLearned().valid)
        return SuggestionRequest::nothingLearned;

    auto captured = std::make_shared<mw::analysis::CapturedAudio>();
    if (! copyLearnCapture (*captured) || captured->left.empty())
        return SuggestionRequest::learnAgain;

    if (suggestionThread.joinable())
        suggestionThread.join();

    suggesting.store (true);
    suggestionThread = std::thread ([this, captured, task = std::move (job)]
    {
        auto result = task (*captured);
        {
            const std::scoped_lock lock (suggestionMutex);
            suggestion = std::move (result);
            ++suggestionGeneration;
        }
        suggesting.store (false);
    });
    return SuggestionRequest::started;
}

namespace
{
mw::wizard::AudioView viewOf (const mw::analysis::CapturedAudio& captured)
{
    return { captured.sampleRate, captured.left.data(), captured.right.data(), static_cast<int> (captured.left.size()) };
}
}

MasteringWizardProcessor::SuggestionRequest MasteringWizardProcessor::requestSuggestions()
{
    const auto current = getLearned();
    mw::wizard::LearnedInput input;
    input.integratedLufs = current.values.integrated;
    input.loudnessRangeLu = current.values.range;
    input.bandLevelsDb = current.bandLevelsDb;
    const auto target = selectedTarget();

    const auto status = startJob ([this, input, target] (const mw::analysis::CapturedAudio& captured)
    {
        auto result = mw::wizard::suggest (input, viewOf (captured), target);
        const std::scoped_lock lock (suggestionMutex);
        baseSuggestion = result;
        return result;
    });
    if (status == SuggestionRequest::started)
    {
        const std::scoped_lock lock (sessionMutex);
        wizardSession.ticks = mw::wizard::allTicked;
        wizardSession.applied = false;
    }
    return status;
}

MasteringWizardProcessor::SuggestionRequest MasteringWizardProcessor::requestRefit (const mw::wizard::Ticks& ticks)
{
    std::optional<mw::wizard::Suggestion> base;
    {
        const std::scoped_lock lock (suggestionMutex);
        base = baseSuggestion;
    }
    if (! base)
        return requestSuggestions();

    const auto status = startJob ([original = *base, ticks] (const mw::analysis::CapturedAudio& captured)
    {
        return mw::wizard::applyMask (original, ticks, viewOf (captured));
    });
    if (status == SuggestionRequest::started)
    {
        const std::scoped_lock lock (sessionMutex);
        wizardSession.ticks = ticks;
    }
    return status;
}

MasteringWizardProcessor::SuggestionState MasteringWizardProcessor::suggestionState() const
{
    const std::scoped_lock lock (suggestionMutex);
    return { suggesting.load(), suggestionGeneration, suggestion };
}

bool MasteringWizardProcessor::applySuggestions()
{
    std::optional<mw::wizard::Suggestion> current;
    {
        const std::scoped_lock lock (suggestionMutex);
        current = suggestion;
    }
    if (! current)
        return false;

    applySettings (current->settings);

    const std::scoped_lock lock (sessionMutex);
    wizardSession.applied = true;
    wizardSession.target = static_cast<int> (current->target);
    wizardSession.appliedRows = current->tickedRows();
    wizardSession.totalRows = static_cast<int> (current->rows.size());
    wizardSession.afterLufs = current->fit.resultLufs;
    wizardSession.afterTruePeak = current->fit.resultTruePeakDbtp;
    wizardSession.afterRange = current->fit.resultRangeLu;
    wizardSession.ticks = current->ticks;
    return true;
}

WizardSession MasteringWizardProcessor::session() const
{
    const std::scoped_lock lock (sessionMutex);
    return wizardSession;
}

void MasteringWizardProcessor::setWizardStep (int step)
{
    const std::scoped_lock lock (sessionMutex);
    wizardSession.step = juce::jlimit (0, 3, step);
}

void MasteringWizardProcessor::setEditorSize (int width, int height)
{
    const std::scoped_lock lock (sessionMutex);
    wizardSession.editorWidth = width;
    wizardSession.editorHeight = height;
}

void MasteringWizardProcessor::resetWizard()
{
    setPlayingA (false);
    {
        const std::scoped_lock lock (suggestionMutex);
        suggestion.reset();
        baseSuggestion.reset();
    }
    const std::scoped_lock lock (sessionMutex);
    const auto width = wizardSession.editorWidth;
    const auto height = wizardSession.editorHeight;
    wizardSession = {};
    wizardSession.editorWidth = width;
    wizardSession.editorHeight = height;
}

AbMatch MasteringWizardProcessor::abMatch() const
{
    const auto current = getLearned();
    const auto s = session();
    AbMatch match;
    if (! current.valid || ! s.applied || ! std::isfinite (s.afterLufs))
        return match;

    match.available = true;
    match.gainDb = s.afterLufs - current.values.integrated;
    constexpr double headroomCeiling = -1.0;
    if (std::isfinite (current.values.truePeak) && current.values.truePeak + match.gainDb > headroomCeiling)
    {
        match.cappedByDb = current.values.truePeak + match.gainDb - headroomCeiling;
        match.gainDb -= match.cappedByDb;
    }
    match.playsAtLufs = current.values.integrated + match.gainDb;
    return match;
}

void MasteringWizardProcessor::setPlayingA (bool playA)
{
    const auto match = abMatch();
    if (playA && ! match.available)
        playA = false;
    matchGain.store (static_cast<float> (juce::Decibels::decibelsToGain (match.gainDb)));
    playingA.store (playA);
}

juce::AudioProcessorParameter* MasteringWizardProcessor::getBypassParameter() const
{
    return apvts.getParameter (mw::params::bypass);
}

mw::dsp::LoudnessMeter::Snapshot MasteringWizardProcessor::readOutputSnapshot()
{
    outputSnapshots.read (lastOutput);
    return lastOutput;
}

void MasteringWizardProcessor::applySettings (const mw::dsp::MasteringChain::Settings& s)
{
    namespace p = mw::params;
    using mw::dsp::Equaliser;
    const auto set = [this] (const char* id, double value)
    {
        auto* param = apvts.getParameter (id);
        param->beginChangeGesture();
        param->setValueNotifyingHost (param->convertTo0to1 (static_cast<float> (value)));
        param->endChangeGesture();
    };

    set (p::eqLowFreq, s.eq[Equaliser::lowShelf].frequency);
    set (p::eqLowGain, s.eq[Equaliser::lowShelf].gainDb);
    set (p::eqBell1Freq, s.eq[Equaliser::bell1].frequency);
    set (p::eqBell1Gain, s.eq[Equaliser::bell1].gainDb);
    set (p::eqBell1Q, s.eq[Equaliser::bell1].q);
    set (p::eqBell2Freq, s.eq[Equaliser::bell2].frequency);
    set (p::eqBell2Gain, s.eq[Equaliser::bell2].gainDb);
    set (p::eqBell2Q, s.eq[Equaliser::bell2].q);
    set (p::eqHighFreq, s.eq[Equaliser::highShelf].frequency);
    set (p::eqHighGain, s.eq[Equaliser::highShelf].gainDb);
    set (p::eqBypass, s.eqBypass ? 1.0 : 0.0);
    set (p::compThreshold, s.compressor.thresholdDb);
    set (p::compRatio, s.compressor.ratio);
    set (p::compKnee, s.compressor.kneeDb);
    set (p::compAttack, s.compressor.attackMs);
    set (p::compRelease, s.compressor.releaseMs);
    set (p::compSidechainHpf, s.compressor.sidechainHz);
    set (p::compMakeup, s.compressor.makeupDb);
    set (p::compBypass, s.compressorBypass ? 1.0 : 0.0);
    set (p::limDrive, s.limiter.driveDb);
    set (p::limCeiling, s.limiter.ceilingDb);
    set (p::limRelease, s.limiter.releaseMs);
    set (p::limBypass, s.limiterBypass ? 1.0 : 0.0);
    set (p::outputGain, s.outputGainDb);
}

juce::AudioProcessorValueTreeState::ParameterLayout MasteringWizardProcessor::createParameterLayout()
{
    namespace p = mw::params;
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    auto addFloat = [&layout] (const char* id, const char* name, float min, float max, float def, const char* unit,
                               float centre, int decimals)
    {
        juce::NormalisableRange<float> range (min, max);
        if (centre > min && centre < max)
            range.setSkewForCentre (centre);
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { id, 1 }, name, range, def,
            juce::AudioParameterFloatAttributes()
                .withLabel (unit)
                .withStringFromValueFunction ([decimals] (float v, int)
                {
                    const auto scale = std::pow (10.0f, static_cast<float> (decimals));
                    auto rounded = std::round (v * scale) / scale;
                    if (std::fpclassify (rounded) == FP_ZERO)
                        rounded = 0.0f;
                    return juce::String (rounded, decimals);
                })));
    };

    auto addBool = [&layout] (const char* id, const char* name, bool def)
    {
        layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { id, 1 }, name, def));
    };

    addFloat (p::eqLowFreq, "EQ Low Shelf Freq", 20.0f, 500.0f, 100.0f, "Hz", 100.0f, 0);
    addFloat (p::eqLowGain, "EQ Low Shelf Gain", -12.0f, 12.0f, 0.0f, "dB", 0.0f, 1);
    addFloat (p::eqBell1Freq, "EQ Bell 1 Freq", 50.0f, 2000.0f, 400.0f, "Hz", 400.0f, 0);
    addFloat (p::eqBell1Gain, "EQ Bell 1 Gain", -12.0f, 12.0f, 0.0f, "dB", 0.0f, 1);
    addFloat (p::eqBell1Q, "EQ Bell 1 Q", 0.3f, 4.0f, 1.0f, "", 1.0f, 2);
    addFloat (p::eqBell2Freq, "EQ Bell 2 Freq", 500.0f, 12000.0f, 3000.0f, "Hz", 3000.0f, 0);
    addFloat (p::eqBell2Gain, "EQ Bell 2 Gain", -12.0f, 12.0f, 0.0f, "dB", 0.0f, 1);
    addFloat (p::eqBell2Q, "EQ Bell 2 Q", 0.3f, 4.0f, 1.0f, "", 1.0f, 2);
    addFloat (p::eqHighFreq, "EQ High Shelf Freq", 2000.0f, 16000.0f, 8000.0f, "Hz", 8000.0f, 0);
    addFloat (p::eqHighGain, "EQ High Shelf Gain", -12.0f, 12.0f, 0.0f, "dB", 0.0f, 1);
    addBool (p::eqBypass, "EQ Bypass", false);

    addFloat (p::compThreshold, "Comp Threshold", -40.0f, 0.0f, -18.0f, "dB", 0.0f, 1);
    addFloat (p::compRatio, "Comp Ratio", 1.5f, 4.0f, 2.0f, ":1", 0.0f, 2);
    addFloat (p::compKnee, "Comp Knee", 0.0f, 12.0f, 6.0f, "dB", 0.0f, 1);
    addFloat (p::compAttack, "Comp Attack", 0.1f, 100.0f, 10.0f, "ms", 10.0f, 1);
    addFloat (p::compRelease, "Comp Release", 20.0f, 1000.0f, 150.0f, "ms", 150.0f, 0);
    addFloat (p::compSidechainHpf, "Comp Sidechain HPF", 20.0f, 300.0f, 80.0f, "Hz", 80.0f, 0);
    addFloat (p::compMakeup, "Comp Makeup", 0.0f, 12.0f, 0.0f, "dB", 0.0f, 1);
    addBool (p::compBypass, "Comp Bypass", true);

    addFloat (p::limDrive, "Limiter Drive", 0.0f, 24.0f, 0.0f, "dB", 0.0f, 1);
    addFloat (p::limCeiling, "Limiter Ceiling", -3.0f, 0.0f, -1.0f, "dBTP", 0.0f, 1);
    addFloat (p::limRelease, "Limiter Release", 10.0f, 1000.0f, 100.0f, "ms", 100.0f, 0);
    addBool (p::limBypass, "Limiter Bypass", true);
    addBool (p::bypass, "Bypass", false);

    addFloat (p::outputGain, "Output", -24.0f, 0.0f, 0.0f, "dB", 0.0f, 2);

    juce::StringArray targetNames;
    for (const auto& t : mw::wizard::targets)
        targetNames.add (t.name);
    layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { p::wizardTarget, 1 }, "Wizard Target", targetNames, 0));
    return layout;
}

mw::dsp::MasteringChain::Settings MasteringWizardProcessor::readChainSettings() const noexcept
{
    using mw::dsp::Equaliser;
    const auto value = [] (std::atomic<float>* p) { return static_cast<double> (p->load (std::memory_order_relaxed)); };
    const auto on = [] (std::atomic<float>* p) { return p->load (std::memory_order_relaxed) >= 0.5f; };

    mw::dsp::MasteringChain::Settings settings;
    for (int b = 0; b < Equaliser::numBands; ++b)
    {
        auto& band = settings.eq[static_cast<size_t> (b)];
        band.frequency = value (stage.eqFreq[b]);
        band.gainDb = value (stage.eqGain[b]);
        band.q = b == Equaliser::bell1 ? value (stage.eqBell1Q)
               : b == Equaliser::bell2 ? value (stage.eqBell2Q)
                                       : Equaliser::shelfQ;
    }
    settings.eqBypass = on (stage.eqBypass);

    auto& comp = settings.compressor;
    comp.thresholdDb = value (stage.compThreshold);
    comp.ratio = value (stage.compRatio);
    comp.kneeDb = value (stage.compKnee);
    comp.attackMs = value (stage.compAttack);
    comp.releaseMs = value (stage.compRelease);
    comp.sidechainHz = value (stage.compSidechainHpf);
    comp.makeupDb = value (stage.compMakeup);
    settings.compressorBypass = on (stage.compBypass);

    settings.limiter = { value (stage.limDrive), value (stage.limCeiling), value (stage.limRelease) };
    settings.limiterBypass = on (stage.limBypass);
    settings.outputGainDb = value (gainDb);
    return settings;
}

void MasteringWizardProcessor::prepareToPlay (double sampleRate, int)
{
    meterChannels = juce::jlimit (1, mw::dsp::LoudnessMeter::maxChannels, getTotalNumInputChannels());
    liveMeter.prepare (sampleRate, meterChannels);
    learnMeter.prepare (sampleRate, meterChannels);
    publishInterval = juce::jmax (1, juce::roundToInt (sampleRate * 0.1));
    tonalAnalyser.prepare (sampleRate);
    samplesUntilPublish = 0;

    outputChannels = juce::jlimit (1, 2, getTotalNumOutputChannels());
    chain.setSettings (readChainSettings());
    chain.prepare (sampleRate, outputChannels);
    latency = chain.latencySamples();
    setLatencySamples (latency);

    outputMeter.prepare (sampleRate, outputChannels);
    for (auto& ring : dryRing)
        ring.assign (static_cast<size_t> (latency + maxChunk + 1), 0.0f);
    dryWritePos = 0;
    fadeSamples = juce::jmax (1, juce::roundToInt (sampleRate * 0.02));
    const bool bypassed = bypassParam->load() >= 0.5f;
    wetMix = bypassed || playingA.load() ? 0.0 : 1.0;
    dryGain = bypassed ? 1.0 : (playingA.load() ? static_cast<double> (matchGain.load()) : 1.0);
}

void MasteringWizardProcessor::releaseResources() {}

bool MasteringWizardProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto& out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;
    return out == layouts.getMainInputChannelSet();
}

void MasteringWizardProcessor::handleCommands() noexcept
{
    const auto commands = pendingCommands.exchange (0, std::memory_order_acquire);

    if ((commands & startLearnCommand) != 0)
    {
        learnMeter.reset();
        activeSession = requestedSession.load (std::memory_order_acquire);
        samplesUntilPublish = 0;
    }

    if ((commands & resetLiveCommand) != 0)
    {
        liveMeter.reset();
        outputMeter.reset();
        samplesUntilPublish = 0;
    }

    learnActive = learning.load (std::memory_order_acquire);
}

void MasteringWizardProcessor::publishSnapshots() noexcept
{
    liveSnapshots.publish (liveMeter.snapshot());
    outputSnapshots.publish (outputMeter.snapshot());
    if (learnActive)
        learnSnapshots.publish ({ activeSession, learnMeter.snapshot() });
}

void MasteringWizardProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const auto numInputs = getTotalNumInputChannels();
    const auto numOutputs = getTotalNumOutputChannels();
    const auto numSamples = buffer.getNumSamples();

    for (auto ch = numInputs; ch < numOutputs; ++ch)
        buffer.clear (ch, 0, numSamples);

    handleCommands();
    chain.setSettings (readChainSettings());

    const auto channels = juce::jmin (outputChannels, buffer.getNumChannels());
    std::array<float*, 2> pointers {};
    for (int start = 0; start < numSamples; start += maxChunk)
    {
        const auto n = juce::jmin (maxChunk, numSamples - start);
        for (int ch = 0; ch < channels; ++ch)
            pointers[static_cast<size_t> (ch)] = buffer.getWritePointer (ch, start);
        processChunk (pointers.data(), channels, n);
    }
}

void MasteringWizardProcessor::processChunk (float* const* channels, int numChannels, int numSamples) noexcept
{
    if (numChannels >= meterChannels && meterChannels > 0)
    {
        const auto* const* input = const_cast<const float* const*> (channels);
        liveMeter.process (input, numSamples);
        if (learnActive)
        {
            learnMeter.process (input, numSamples);
            tonalAnalyser.push (input[0], input[meterChannels > 1 ? 1 : 0], numSamples);
        }
    }

    const auto ringSize = static_cast<int> (dryRing[0].size());
    const auto writeStart = dryWritePos;
    for (int ch = 0; ch < numChannels; ++ch)
    {
        auto& ring = dryRing[static_cast<size_t> (ch)];
        for (int i = 0; i < numSamples; ++i)
            ring[static_cast<size_t> ((writeStart + i) % ringSize)] = channels[ch][i];
    }
    dryWritePos = (writeStart + numSamples) % ringSize;

    chain.process (channels, numSamples);

    const bool bypassed = bypassParam->load (std::memory_order_relaxed) >= 0.5f;
    const bool aSide = playingA.load (std::memory_order_relaxed);
    const double wetTarget = bypassed || aSide ? 0.0 : 1.0;
    const double dryTarget = bypassed ? 1.0 : (aSide ? static_cast<double> (matchGain.load (std::memory_order_relaxed)) : dryGain);
    const bool steadyWet = std::fpclassify (wetMix - 1.0) == FP_ZERO && std::fpclassify (wetTarget - 1.0) == FP_ZERO;

    if (! steadyWet)
    {
        const double wetStep = (wetTarget - wetMix) / fadeSamples;
        const double dryStep = (dryTarget - dryGain) / fadeSamples;
        for (int i = 0; i < numSamples; ++i)
        {
            if (std::abs (wetTarget - wetMix) <= std::abs (wetStep))
                wetMix = wetTarget;
            else
                wetMix += wetStep;
            if (std::abs (dryTarget - dryGain) <= std::abs (dryStep))
                dryGain = dryTarget;
            else
                dryGain += dryStep;

            const auto readIndex = ((writeStart + i - latency) % ringSize + ringSize) % ringSize;
            for (int ch = 0; ch < numChannels; ++ch)
            {
                const double dry = dryRing[static_cast<size_t> (ch)][static_cast<size_t> (readIndex)];
                const double wet = channels[ch][i];
                const bool pureDry = std::fpclassify (wetMix) == FP_ZERO && std::fpclassify (dryGain - 1.0) == FP_ZERO;
                channels[ch][i] = pureDry ? static_cast<float> (dry) : static_cast<float> (wet * wetMix + dry * dryGain * (1.0 - wetMix));
            }
        }
    }
    else
    {
        dryGain = dryTarget;
    }

    if (numChannels >= 1)
    {
        outputMeter.process (const_cast<const float* const*> (channels), numSamples);
    }

    samplesUntilPublish -= numSamples;
    if (samplesUntilPublish <= 0)
    {
        publishSnapshots();
        samplesUntilPublish = juce::jmax (1, samplesUntilPublish + publishInterval);
    }
}

void MasteringWizardProcessor::startLearn()
{
    const auto session = requestedSession.fetch_add (1, std::memory_order_acq_rel) + 1;
    tonalAnalyser.beginSession (session);
    learnCompletion.reset();
    learning.store (true, std::memory_order_release);
    pendingCommands.fetch_or (startLearnCommand, std::memory_order_release);
}

bool MasteringWizardProcessor::stopLearn()
{
    if (! learning.exchange (false, std::memory_order_acq_rel))
        return false;

    learnSnapshots.read (lastLearn);
    if (lastLearn.session != requestedSession.load (std::memory_order_acquire) || ! std::isfinite (lastLearn.values.integrated))
        return false;

    refreshTonal();
    std::optional<mw::dsp::tonal::BandValues> bands;
    if (lastTonal.session == lastLearn.session && lastTonal.frames > 0)
        bands = mw::dsp::tonal::levelsFromEnergies (lastTonal.energies);

    const std::scoped_lock lock (learnedMutex);
    learned.valid = true;
    learned.values = lastLearn.values;
    learned.bandLevelsDb = bands;
    return true;
}

bool MasteringWizardProcessor::pollLearn()
{
    if (! learning.load (std::memory_order_acquire))
        return false;
    if (! learnCompletion.update (readLearnSnapshot()))
        return false;
    return stopLearn();
}

void MasteringWizardProcessor::refreshTonal() noexcept
{
    tonalAnalyser.read (lastTonal);
}

mw::analysis::TonalSnapshot MasteringWizardProcessor::readTonalSnapshot()
{
    refreshTonal();
    if (lastTonal.session != requestedSession.load (std::memory_order_acquire))
        return {};
    return lastTonal;
}

bool MasteringWizardProcessor::copyLearnCapture (mw::analysis::CapturedAudio& out) const
{
    return tonalAnalyser.copyCapture (requestedSession.load (std::memory_order_acquire), out);
}

std::optional<mw::dsp::tonal::Report> MasteringWizardProcessor::readLearnTonal()
{
    const auto snapshot = readTonalSnapshot();
    if (snapshot.frames == 0)
        return std::nullopt;
    const auto levels = mw::dsp::tonal::levelsFromEnergies (snapshot.energies);
    if (! levels)
        return std::nullopt;
    return mw::dsp::tonal::compare (*levels, reference);
}

std::optional<mw::dsp::tonal::Report> MasteringWizardProcessor::learnedTonal (const mw::dsp::tonal::ReferenceCurve& curve) const
{
    const auto current = getLearned();
    if (! current.valid || ! current.bandLevelsDb)
        return std::nullopt;
    return mw::dsp::tonal::compare (*current.bandLevelsDb, curve);
}

std::optional<mw::dsp::tonal::Report> MasteringWizardProcessor::learnedTonal() const
{
    const auto current = getLearned();
    if (! current.valid || ! current.bandLevelsDb)
        return std::nullopt;
    return mw::dsp::tonal::compare (*current.bandLevelsDb, reference);
}

void MasteringWizardProcessor::resetLiveMeter()
{
    pendingCommands.fetch_or (resetLiveCommand, std::memory_order_release);
}

mw::dsp::LoudnessMeter::Snapshot MasteringWizardProcessor::readLiveSnapshot()
{
    liveSnapshots.read (lastLive);
    return lastLive;
}

mw::dsp::LoudnessMeter::Snapshot MasteringWizardProcessor::readLearnSnapshot()
{
    learnSnapshots.read (lastLearn);
    if (lastLearn.session != requestedSession.load (std::memory_order_acquire))
        return {};
    return lastLearn.values;
}

LearnedAnalysis MasteringWizardProcessor::getLearned() const
{
    const std::scoped_lock lock (learnedMutex);
    return learned;
}

juce::AudioProcessorEditor* MasteringWizardProcessor::createEditor()
{
    return new MasteringWizardEditor (*this);
}

bool MasteringWizardProcessor::hasEditor() const { return true; }

const juce::String MasteringWizardProcessor::getName() const { return JucePlugin_Name; }
bool MasteringWizardProcessor::acceptsMidi() const { return false; }
bool MasteringWizardProcessor::producesMidi() const { return false; }
bool MasteringWizardProcessor::isMidiEffect() const { return false; }
double MasteringWizardProcessor::getTailLengthSeconds() const { return 0.0; }

int MasteringWizardProcessor::getNumPrograms() { return 1; }
int MasteringWizardProcessor::getCurrentProgram() { return 0; }
void MasteringWizardProcessor::setCurrentProgram (int) {}
const juce::String MasteringWizardProcessor::getProgramName (int) { return {}; }
void MasteringWizardProcessor::changeProgramName (int, const juce::String&) {}

void MasteringWizardProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto xml = apvts.copyState().createXml();
    if (xml == nullptr)
        return;

    const auto current = getLearned();
    if (current.valid)
        xml->addChildElement (learnedToXml (current).release());
    xml->addChildElement (sessionToXml (session()).release());

    copyXmlToBinary (*xml, destData);
}

void MasteringWizardProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType()))
        return;

    LearnedAnalysis restored;
    if (auto* element = xml->getChildByName (learnedTag))
    {
        restored = learnedFromXml (*element);
        xml->removeChildElement (element, true);
    }

    WizardSession restoredSession;
    if (auto* element = xml->getChildByName (wizardTag))
    {
        restoredSession = sessionFromXml (*element);
        xml->removeChildElement (element, true);
    }

    apvts.replaceState (juce::ValueTree::fromXml (*xml));

    {
        const std::scoped_lock lock (learnedMutex);
        learned = restored;
    }
    {
        const std::scoped_lock lock (suggestionMutex);
        suggestion.reset();
        baseSuggestion.reset();
    }
    playingA.store (false);
    const std::scoped_lock lock (sessionMutex);
    wizardSession = restoredSession;
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new MasteringWizardProcessor();
}
