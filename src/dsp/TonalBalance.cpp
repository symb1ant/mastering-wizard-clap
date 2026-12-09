// SPDX-License-Identifier: AGPL-3.0-or-later
#include "dsp/TonalBalance.h"

#include <cmath>

namespace mw::dsp::tonal
{
namespace
{
void removeMean (BandValues& values) noexcept
{
    double mean = 0.0;
    for (auto v : values)
        mean += v;
    mean /= numBands;
    for (auto& v : values)
        v -= mean;
}
}

double bandCentreHz (int band) noexcept
{
    const auto& b = bands[static_cast<size_t> (band)];
    return std::sqrt (b.low * b.high);
}

double bandOctaves (int band) noexcept
{
    const auto& b = bands[static_cast<size_t> (band)];
    return std::log2 (b.high / b.low);
}

std::optional<BandValues> levelsFromEnergies (const BandValues& energies) noexcept
{
    BandValues levels {};
    for (int b = 0; b < numBands; ++b)
    {
        const auto e = energies[static_cast<size_t> (b)];
        if (! (e > 0.0) || ! std::isfinite (e))
            return std::nullopt;
        levels[static_cast<size_t> (b)] = 10.0 * std::log10 (e / bandOctaves (b));
    }
    removeMean (levels);
    return levels;
}

BandValues referenceLevels (const ReferenceCurve& reference) noexcept
{
    BandValues levels {};
    for (int b = 0; b < numBands; ++b)
        levels[static_cast<size_t> (b)] = reference.tiltDbPerOctave * std::log2 (bandCentreHz (b) / 1000.0);
    removeMean (levels);
    return levels;
}

double fitTilt (const BandValues& valuesDb) noexcept
{
    double meanX = 0.0, meanY = 0.0;
    for (int b = 0; b < numBands; ++b)
    {
        meanX += std::log2 (bandCentreHz (b));
        meanY += valuesDb[static_cast<size_t> (b)];
    }
    meanX /= numBands;
    meanY /= numBands;

    double covariance = 0.0, variance = 0.0;
    for (int b = 0; b < numBands; ++b)
    {
        const auto dx = std::log2 (bandCentreHz (b)) - meanX;
        covariance += dx * (valuesDb[static_cast<size_t> (b)] - meanY);
        variance += dx * dx;
    }
    return covariance / variance;
}

Report compare (const BandValues& levelsDb, const ReferenceCurve& reference) noexcept
{
    const auto ref = referenceLevels (reference);
    Report report;
    for (size_t b = 0; b < numBands; ++b)
        report.differenceDb[b] = levelsDb[b] - ref[b];
    removeMean (report.differenceDb);
    report.tiltDbPerOctave = fitTilt (report.differenceDb);
    return report;
}
}
