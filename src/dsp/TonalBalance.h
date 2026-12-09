// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <array>
#include <optional>

namespace mw::dsp::tonal
{
constexpr int numBands = 6;

struct Band
{
    const char* name;
    double low;
    double high;
};

inline constexpr std::array<Band, numBands> bands { {
    { "Sub", 20.0, 60.0 },
    { "Low", 60.0, 250.0 },
    { "Low-mid", 250.0, 800.0 },
    { "Mid", 800.0, 3000.0 },
    { "Presence", 3000.0, 8000.0 },
    { "Air", 8000.0, 20000.0 },
} };

using BandValues = std::array<double, numBands>;

struct ReferenceCurve
{
    double tiltDbPerOctave = 0.0;
};

struct Report
{
    BandValues differenceDb {};
    double tiltDbPerOctave = 0.0;
};

double bandCentreHz (int band) noexcept;
double bandOctaves (int band) noexcept;

std::optional<BandValues> levelsFromEnergies (const BandValues& energies) noexcept;
BandValues referenceLevels (const ReferenceCurve& reference) noexcept;
Report compare (const BandValues& levelsDb, const ReferenceCurve& reference) noexcept;
double fitTilt (const BandValues& valuesDb) noexcept;
}
