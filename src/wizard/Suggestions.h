// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "dsp/MasteringChain.h"
#include "dsp/TonalBalance.h"
#include "wizard/Targets.h"

#include <optional>
#include <string>
#include <vector>

namespace mw::wizard
{
struct LearnedInput
{
    double integratedLufs = -23.0;
    double loudnessRangeLu = 6.0;
    std::optional<dsp::tonal::BandValues> bandLevelsDb;
};

struct AudioView
{
    double sampleRate = 48000.0;
    const float* left = nullptr;
    const float* right = nullptr;
    int numFrames = 0;
};

struct EqSuggestion
{
    std::array<dsp::Equaliser::BandSettings, dsp::Equaliser::numBands> bands {};
    std::array<double, dsp::Equaliser::numBands> differencesDb {};
    bool hasTonalData = false;
    std::vector<std::string> sentences;
};

struct CompressorSuggestion
{
    dsp::GlueCompressor::Settings settings;
    double rangeLu = 0.0;
    double reductionDb = 0.0;
    std::string sentence;
};

enum class RowKind
{
    eqLowShelf,
    eqBell1,
    eqBell2,
    eqHighShelf,
    compressor,
    limiter
};

inline constexpr int numRowKinds = 6;

struct Row
{
    RowKind kind = RowKind::limiter;
    std::string title;
    std::string value;
    std::string reason;
};

using Ticks = std::array<bool, numRowKinds>;

inline constexpr Ticks allTicked { true, true, true, true, true, true };

struct LoudnessFit
{
    double driveDb = 0.0;
    double outputGainDb = 0.0;
    double resultLufs = 0.0;
    double resultTruePeakDbtp = 0.0;
    double resultRangeLu = 0.0;
    bool reachable = true;
    int passes = 0;
    std::string sentence;
};

struct Suggestion
{
    Target target = Target::streaming;
    dsp::MasteringChain::Settings settings;
    std::vector<std::string> explanations;
    LoudnessFit fit;
    EqSuggestion eq;
    CompressorSuggestion compressor;
    double inputLufs = 0.0;
    std::vector<Row> rows;
    Ticks ticks = allTicked;

    int tickedRows() const;
};

EqSuggestion suggestEq (const std::optional<dsp::tonal::BandValues>& bandLevelsDb, const TargetSpec& target);
CompressorSuggestion suggestCompressor (double loudnessRangeLu, double integratedLufs, const TargetSpec& target);
LoudnessFit fitLoudness (const AudioView& audio, dsp::MasteringChain::Settings settings, const TargetSpec& target);
Suggestion suggest (const LearnedInput& learned, const AudioView& audio, Target target);
Suggestion applyMask (const Suggestion& base, const Ticks& ticks, const AudioView& audio);
std::vector<Row> buildRows (const Suggestion& suggestion);

std::vector<float> simulate (const AudioView& audio, const dsp::MasteringChain::Settings& settings, std::vector<float>& rightOut);
}
