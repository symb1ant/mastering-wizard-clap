// SPDX-License-Identifier: AGPL-3.0-or-later
#include "dsp/PinkNoise.h"
#include "dsp/LoudnessMeter.h"
#include "wizard/Suggestions.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <cmath>
#include <string>
#include <vector>

using namespace mw::wizard;
using mw::dsp::Equaliser;
using mw::dsp::tonal::BandValues;

namespace
{
BandValues levelsWithDifference (const BandValues& difference)
{
    const auto reference = mw::dsp::tonal::referenceLevels ({ referenceTiltDbPerOctave });
    BandValues levels {};
    for (size_t b = 0; b < levels.size(); ++b)
        levels[b] = reference[b] + difference[b];
    return levels;
}

bool contains (const std::string& text, const char* fragment)
{
    return text.find (fragment) != std::string::npos;
}

struct Audio
{
    std::vector<float> left;
    std::vector<float> right;

    AudioView view() const { return { 48000.0, left.data(), right.data(), static_cast<int> (left.size()) }; }
};

Audio pinkAt (double scale, double seconds = 10.0)
{
    Audio a;
    mw::dsp::PinkNoise l (11), r (12);
    const auto count = static_cast<size_t> (seconds * 48000.0);
    for (size_t i = 0; i < count; ++i)
    {
        a.left.push_back (static_cast<float> (scale * l.nextSample()));
        a.right.push_back (static_cast<float> (scale * r.nextSample()));
    }
    return a;
}
}

TEST_CASE ("Targets match their specifications", "[wizard]")
{
    CHECK (spec (Target::streaming).integratedLufs == Catch::Approx (-14.0));
    CHECK (spec (Target::streaming).ceilingDbtp == Catch::Approx (-1.0));
    CHECK (spec (Target::loud).integratedLufs == Catch::Approx (-9.0));
    CHECK (spec (Target::loud).ceilingDbtp == Catch::Approx (-0.3));
    CHECK (spec (Target::podcast).integratedLufs == Catch::Approx (-16.0));
    CHECK (spec (Target::gentle).integratedLufs == Catch::Approx (-16.0));
    CHECK (targetFromKey ("loud") == Target::loud);
    CHECK_FALSE (targetFromKey ("nope").has_value());
}

TEST_CASE ("EQ suggests half the difference, capped and with a dead band", "[wizard][eq]")
{
    const auto levels = levelsWithDifference ({ 4.0, 4.0, 2.0, 0.0, -4.0, -6.0 });
    const auto eq = suggestEq (levels, spec (Target::streaming));

    CHECK (eq.bands[Equaliser::lowShelf].gainDb == Catch::Approx (-2.0));
    CHECK (eq.bands[Equaliser::bell1].gainDb == Catch::Approx (-1.0));
    CHECK (eq.bands[Equaliser::bell2].gainDb == Catch::Approx (0.0));
    CHECK (eq.bands[Equaliser::highShelf].gainDb == Catch::Approx (2.5));

    REQUIRE (eq.sentences.size() == 4);
    CHECK (contains (eq.sentences[0], "Cutting 2.0 dB of low end"));
    CHECK (contains (eq.sentences[1], "boxy"));
    CHECK (contains (eq.sentences[2], "Leaving the mids alone"));
    CHECK (contains (eq.sentences[3], "Boosting the top end by 2.5 dB"));

    const auto extreme = suggestEq (levelsWithDifference ({ 12.0, 12.0, -4.0, -4.0, -8.0, -8.0 }), spec (Target::streaming));
    CHECK (extreme.bands[Equaliser::lowShelf].gainDb == Catch::Approx (-3.0));
    CHECK (extreme.bands[Equaliser::highShelf].gainDb == Catch::Approx (3.0));
}

TEST_CASE ("EQ stays flat without tonal data", "[wizard][eq]")
{
    const auto eq = suggestEq (std::nullopt, spec (Target::streaming));
    for (const auto& band : eq.bands)
        CHECK (band.gainDb == Catch::Approx (0.0));
    REQUIRE (eq.sentences.size() == 1);
}

TEST_CASE ("Compressor ratio grows with loudness range within target limits", "[wizard][comp]")
{
    const auto target = GENERATE (Target::streaming, Target::loud, Target::podcast, Target::gentle);
    const auto& t = spec (target);
    INFO (t.name);

    double previous = 0.0;
    for (double lra = 0.0; lra <= 20.0; lra += 1.0)
    {
        const auto c = suggestCompressor (lra, -18.0, t);
        CHECK (c.settings.ratio >= 1.5);
        CHECK (c.settings.ratio <= t.maxRatio + 1.0e-9);
        CHECK (c.settings.ratio >= previous);
        CHECK (c.settings.makeupDb == Catch::Approx (0.0));
        previous = c.settings.ratio;
    }
    CHECK (suggestCompressor (2.0, -18.0, t).settings.ratio == Catch::Approx (1.5));
    CHECK (suggestCompressor (15.0, -18.0, t).settings.ratio == Catch::Approx (t.maxRatio));
}

TEST_CASE ("Gentle target only compresses lightly", "[wizard][comp]")
{
    const auto c = suggestCompressor (15.0, -18.0, spec (Target::gentle));
    CHECK (c.settings.ratio == Catch::Approx (1.5));
    const double reductionAtIntegrated = mw::dsp::GlueCompressor::staticGainDb (-18.0, c.settings);
    CHECK (reductionAtIntegrated > -1.5);
    CHECK (contains (c.sentence, "light"));
}

TEST_CASE ("Loudness fit lands on every target and stays under the ceiling", "[wizard][fit]")
{
    const auto scale = GENERATE (0.3, 0.6, 1.2);
    const auto target = GENERATE (Target::streaming, Target::loud, Target::podcast, Target::gentle);
    const auto& t = spec (target);
    const auto audio = pinkAt (scale);

    LearnedInput learned;
    const auto suggestion = suggest (learned, audio.view(), target);
    INFO (t.name << " from pink scaled " << scale << ": " << suggestion.fit.resultLufs << " LUFS, " << suggestion.fit.resultTruePeakDbtp
               << " dBTP, drive " << suggestion.fit.driveDb << " dB, output " << suggestion.fit.outputGainDb << " dB, " << suggestion.fit.passes
               << " passes");
    CHECK (suggestion.fit.reachable);
    CHECK (suggestion.fit.resultLufs == Catch::Approx (t.integratedLufs).margin (0.1));
    CHECK (suggestion.fit.resultTruePeakDbtp <= t.ceilingDbtp);

    std::vector<float> right;
    const auto left = simulate (audio.view(), suggestion.settings, right);
    mw::dsp::LoudnessMeter meter;
    meter.prepare (48000.0, 2);
    const float* channels[] = { left.data(), right.data() };
    meter.process (channels, static_cast<int> (left.size()));
    CHECK (meter.integratedLufs() == Catch::Approx (t.integratedLufs).margin (0.1));
}

TEST_CASE ("A mix already louder than the target is turned down", "[wizard][fit]")
{
    const auto audio = pinkAt (3.0);
    const auto suggestion = suggest ({}, audio.view(), Target::podcast);
    CHECK (suggestion.fit.driveDb == Catch::Approx (0.0));
    CHECK (suggestion.fit.outputGainDb < -1.0);
    CHECK (contains (suggestion.fit.sentence, "Turning the output down"));
}

TEST_CASE ("An unreachable target is reported", "[wizard][fit]")
{
    const auto audio = pinkAt (0.01);
    const auto suggestion = suggest ({}, audio.view(), Target::loud);
    CHECK_FALSE (suggestion.fit.reachable);
    CHECK (suggestion.fit.driveDb == Catch::Approx (24.0));
    CHECK (contains (suggestion.fit.sentence, "at most 24 dB"));
}

TEST_CASE ("Every suggestion comes with explanations", "[wizard]")
{
    const auto audio = pinkAt (0.3, 5.0);
    LearnedInput learned;
    learned.bandLevelsDb = levelsWithDifference ({ 2.0, 2.0, 0.0, 0.0, -2.0, -2.0 });
    const auto suggestion = suggest (learned, audio.view(), Target::streaming);
    CHECK (suggestion.explanations.size() == 6);
    for (const auto& e : suggestion.explanations)
    {
        CHECK_FALSE (e.empty());
        CHECK (e.back() == '.');
    }
}

TEST_CASE ("Review rows list only real changes, in display style", "[wizard][rows]")
{
    const auto audio = pinkAt (0.3, 5.0);
    LearnedInput learned;
    learned.integratedLufs = -22.0;
    learned.loudnessRangeLu = 6.2;
    learned.bandLevelsDb = levelsWithDifference ({ 0.2, 0.2, 3.0, 0.0, -2.0, -2.0 });
    const auto s = suggest (learned, audio.view(), Target::streaming);

    REQUIRE (s.rows.size() == 4);
    CHECK (s.rows[0].kind == RowKind::eqBell1);
    CHECK (s.rows[0].title == "EQ \xc2\xb7 low-mid bell");
    CHECK (s.rows[0].value == "-1.5 dB @ 450 Hz");
    CHECK (contains (s.rows[0].reason, "boxier than the Streaming reference around 450 Hz"));
    CHECK (s.rows[1].kind == RowKind::eqHighShelf);
    CHECK (s.rows[1].value == "+1.0 dB @ 6.0 kHz");
    CHECK (contains (s.rows[1].reason, "darker"));
    CHECK (s.rows[2].kind == RowKind::compressor);
    CHECK (contains (s.rows[2].reason, "6.2 LU"));
    CHECK (s.rows[3].kind == RowKind::limiter);
    CHECK (contains (s.rows[3].reason, "up to -14"));
    CHECK (s.tickedRows() == 4);
}

TEST_CASE ("Unticking rows re-fits loudness with what is left", "[wizard][rows]")
{
    const auto audio = pinkAt (0.3, 5.0);
    LearnedInput learned;
    learned.bandLevelsDb = levelsWithDifference ({ 4.0, 4.0, 2.0, 0.0, -4.0, -6.0 });
    const auto base = suggest (learned, audio.view(), Target::streaming);

    auto ticks = allTicked;
    ticks[static_cast<size_t> (RowKind::eqLowShelf)] = false;
    ticks[static_cast<size_t> (RowKind::compressor)] = false;
    const auto masked = applyMask (base, ticks, audio.view());
    CHECK (masked.settings.eq[Equaliser::lowShelf].gainDb == Catch::Approx (0.0));
    CHECK (masked.settings.eq[Equaliser::highShelf].gainDb == Catch::Approx (base.settings.eq[Equaliser::highShelf].gainDb));
    CHECK (masked.settings.compressorBypass);
    CHECK (masked.fit.resultLufs == Catch::Approx (-14.0).margin (0.1));
    CHECK (masked.fit.resultTruePeakDbtp <= -1.0);
    CHECK (masked.tickedRows() == static_cast<int> (masked.rows.size()) - 2);

    auto noLimiter = allTicked;
    noLimiter[static_cast<size_t> (RowKind::limiter)] = false;
    const auto unlimited = applyMask (base, noLimiter, audio.view());
    CHECK (unlimited.settings.limiterBypass);
    CHECK (unlimited.settings.outputGainDb == Catch::Approx (0.0));
    CHECK (contains (unlimited.rows.back().reason, "Unticked"));
    CHECK (unlimited.fit.resultLufs < -16.0);
}

TEST_CASE ("Every target has a card description", "[wizard]")
{
    for (const auto& t : targets)
        CHECK (std::string (t.description).size() > 10);
}
