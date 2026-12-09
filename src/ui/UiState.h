// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "PluginProcessor.h"

#include <optional>

namespace mw::ui
{
enum class Notice
{
    none,
    nothingLearned,
    learnAgain
};

struct UiState
{
    bool learning = false;
    bool bypassed = false;
    dsp::LoudnessMeter::Snapshot live;
    dsp::LoudnessMeter::Snapshot output;
    dsp::LoudnessMeter::Snapshot learnProgress;
    LearnedAnalysis learned;
    std::optional<dsp::tonal::Report> tonal;
    WizardSession session;
    bool suggestionBusy = false;
    std::optional<wizard::Suggestion> suggestion;
    AbMatch ab;
    bool playingA = false;
    wizard::Target target = wizard::Target::streaming;
    double sampleRate = 48000.0;
    int latency = 0;
    Notice notice = Notice::none;
};
}
