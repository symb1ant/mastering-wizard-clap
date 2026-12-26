// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "dsp/LoudnessMeter.h"

namespace mw::wizard
{
class LearnCompletion
{
public:
    struct Settings
    {
        double minimumSeconds = 20.0;
        double maximumSeconds = 60.0;
        double settledSeconds = 10.0;
        double loudnessToleranceLu = 0.3;
        double rangeToleranceLu = 0.5;
        double peakToleranceDb = 0.2;
    };

    LearnCompletion() = default;
    explicit LearnCompletion (const Settings& s) : settings (s) {}

    void reset() noexcept;
    bool update (const dsp::LoudnessMeter::Snapshot& snapshot) noexcept;
    bool complete() const noexcept { return done; }
    double progress() const noexcept { return fraction; }

private:
    bool moved (const dsp::LoudnessMeter::Snapshot& snapshot) const noexcept;

    Settings settings;
    dsp::LoudnessMeter::Snapshot anchor;
    bool anchored = false;
    bool done = false;
    double fraction = 0.0;
};
}
