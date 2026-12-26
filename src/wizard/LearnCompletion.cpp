// SPDX-License-Identifier: AGPL-3.0-or-later
#include "wizard/LearnCompletion.h"

#include <algorithm>
#include <cmath>

namespace mw::wizard
{
namespace
{
bool differs (double a, double b, double tolerance) noexcept
{
    if (! std::isfinite (a) || ! std::isfinite (b))
        return std::isfinite (a) != std::isfinite (b);
    return std::abs (a - b) > tolerance;
}
}

void LearnCompletion::reset() noexcept
{
    anchor = {};
    anchored = false;
    done = false;
    fraction = 0.0;
}

bool LearnCompletion::moved (const dsp::LoudnessMeter::Snapshot& s) const noexcept
{
    return differs (s.integrated, anchor.integrated, settings.loudnessToleranceLu)
           || differs (s.shortTermMax, anchor.shortTermMax, settings.loudnessToleranceLu)
           || differs (s.range, anchor.range, settings.rangeToleranceLu)
           || differs (s.truePeak, anchor.truePeak, settings.peakToleranceDb);
}

bool LearnCompletion::update (const dsp::LoudnessMeter::Snapshot& s) noexcept
{
    if (done)
        return true;

    if (! std::isfinite (s.integrated))
    {
        anchored = false;
        fraction = 0.0;
        return false;
    }

    if (! anchored || s.seconds < anchor.seconds || moved (s))
    {
        anchor = s;
        anchored = true;
    }

    const double settledFor = s.seconds - anchor.seconds;
    const double towardsMinimum = s.seconds / settings.minimumSeconds;
    const double towardsSettled = settledFor / settings.settledSeconds;
    const double towardsMaximum = s.seconds / settings.maximumSeconds;
    fraction = std::clamp (std::max (std::min (towardsMinimum, towardsSettled), towardsMaximum), 0.0, 1.0);
    done = fraction >= 1.0;
    return done;
}
}
