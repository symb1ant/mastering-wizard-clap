// SPDX-License-Identifier: AGPL-3.0-or-later
#include "wizard/Suggestions.h"

#include "dsp/LoudnessMeter.h"
#include "dsp/ReferenceTruePeak.h"

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>

namespace mw::wizard
{
namespace
{
constexpr double maxEqMoveDb = 3.0;
constexpr double eqDeadBandDb = 0.5;
constexpr double fitToleranceLu = 0.1;
constexpr double reachToleranceLu = 0.5;
constexpr int maxFitPasses = 6;
constexpr double maxDriveDb = 24.0;
constexpr int simulationBlock = 1024;

struct EqRegion
{
    const char* name;
    const char* tooMuch;
    const char* tooLittle;
    double frequency;
    double q;
};

constexpr std::array<EqRegion, dsp::Equaliser::numBands> regions { {
    { "low end", "has more bass than", "is thin in the bass compared with", 120.0, dsp::Equaliser::shelfQ },
    { "low-mids", "is boxy compared with", "lacks warmth compared with", 450.0, 0.9 },
    { "mids", "is forward in the mids compared with", "sounds hollow compared with", 1600.0, 0.9 },
    { "top end", "is brighter than", "is dull compared with", 6000.0, dsp::Equaliser::shelfQ },
} };

double roundToTenth (double v)
{
    const double r = std::round (v * 10.0) / 10.0;
    return std::fpclassify (r) == FP_ZERO ? 0.0 : r;
}

struct Measured
{
    double integrated = 0.0;
    double range = 0.0;
};

Measured measureOutput (const std::vector<float>& left, const std::vector<float>& right, double sampleRate, bool stereo)
{
    dsp::LoudnessMeter meter;
    meter.prepare (sampleRate, stereo ? 2 : 1);
    const float* channels[] = { left.data(), right.data() };
    meter.process (channels, static_cast<int> (left.size()));
    return { meter.integratedLufs(), meter.loudnessRangeLu() };
}

std::string formatText (const char* pattern, ...) __attribute__ ((format (printf, 1, 2)));

std::string formatText (const char* pattern, ...)
{
    char text[256];
    va_list args;
    va_start (args, pattern);
    std::vsnprintf (text, sizeof (text), pattern, args);
    va_end (args);
    return text;
}

std::string frequencyText (double hz)
{
    return hz >= 1000.0 ? formatText ("%.1f kHz", hz / 1000.0) : formatText ("%.0f Hz", hz);
}
}

EqSuggestion suggestEq (const std::optional<dsp::tonal::BandValues>& bandLevelsDb, const TargetSpec& target)
{
    using dsp::Equaliser;
    EqSuggestion result;
    for (int b = 0; b < Equaliser::numBands; ++b)
    {
        const auto& region = regions[static_cast<size_t> (b)];
        result.bands[static_cast<size_t> (b)] = { region.frequency, 0.0, region.q };
    }

    if (! bandLevelsDb)
    {
        result.sentences.emplace_back ("Leaving the EQ flat because Learn has no tonal balance for this mix.");
        return result;
    }

    const auto report = dsp::tonal::compare (*bandLevelsDb, { referenceTiltDbPerOctave });
    const auto& d = report.differenceDb;
    const std::array<double, Equaliser::numBands> differences { (d[0] + d[1]) / 2.0, d[2], d[3], (d[4] + d[5]) / 2.0 };
    result.differencesDb = differences;
    result.hasTonalData = true;

    for (int b = 0; b < Equaliser::numBands; ++b)
    {
        const auto idx = static_cast<size_t> (b);
        const auto& region = regions[idx];
        double gain = roundToTenth (std::clamp (-0.5 * differences[idx], -maxEqMoveDb, maxEqMoveDb));
        if (std::abs (gain) < eqDeadBandDb)
            gain = 0.0;
        result.bands[idx].gainDb = gain;

        char text[256];
        if (gain < 0.0)
            std::snprintf (text, sizeof (text), "Cutting %.1f dB of %s because the mix %s the %s reference.", -gain, region.name,
                           region.tooMuch, target.name);
        else if (gain > 0.0)
            std::snprintf (text, sizeof (text), "Boosting the %s by %.1f dB because the mix %s the %s reference.", region.name, gain,
                           region.tooLittle, target.name);
        else
            std::snprintf (text, sizeof (text), "Leaving the %s alone because they are within 1 dB of the %s reference.", region.name,
                           target.name);
        result.sentences.emplace_back (text);
    }
    return result;
}

CompressorSuggestion suggestCompressor (double loudnessRangeLu, double integratedLufs, const TargetSpec& target)
{
    CompressorSuggestion result;
    const double range = std::isfinite (loudnessRangeLu) ? loudnessRangeLu : 6.0;
    const double t = std::clamp ((range - 4.0) / 8.0, 0.0, 1.0);
    const double ratio = roundToTenth (1.5 + t * (target.maxRatio - 1.5));
    const double reduction = target.typicalReductionDb * (0.5 + 0.5 * t);
    const double level = std::isfinite (integratedLufs) ? integratedLufs : -23.0;
    const double threshold = roundToTenth (std::clamp (level - reduction / (1.0 - 1.0 / ratio), -40.0, 0.0));

    result.rangeLu = range;
    result.reductionDb = reduction;
    auto& s = result.settings;
    s.thresholdDb = threshold;
    s.ratio = ratio;
    s.kneeDb = 6.0;
    s.attackMs = target.attackMs;
    s.releaseMs = target.releaseMs;
    s.sidechainHz = target.sidechainHz;
    s.makeupDb = 0.0;

    char text[256];
    if (target.id == Target::gentle)
        std::snprintf (text, sizeof (text),
                       "Using only light %.1f:1 compression, as the Gentle target asks, for about %.1f dB of gain reduction on typical "
                       "passages.",
                       ratio, reduction);
    else
        std::snprintf (text, sizeof (text),
                       "Compressing at %.1f:1 because the loudness range is %s (%.1f LU); expect about %.1f dB of gain reduction on "
                       "typical passages.",
                       ratio, range < 5.0 ? "already narrow" : range < 9.0 ? "moderate" : "wide", range, reduction);
    result.sentence = text;
    return result;
}

std::vector<float> simulate (const AudioView& audio, const dsp::MasteringChain::Settings& settings, std::vector<float>& rightOut)
{
    const bool stereo = audio.right != nullptr;
    dsp::MasteringChain chain;
    chain.setSettings (settings);
    chain.prepare (audio.sampleRate, stereo ? 2 : 1);

    const auto latency = chain.latencySamples();
    const auto total = audio.numFrames + latency;
    std::vector<float> left (static_cast<size_t> (total), 0.0f);
    std::vector<float> right (static_cast<size_t> (total), 0.0f);
    std::copy (audio.left, audio.left + audio.numFrames, left.begin());
    if (stereo)
        std::copy (audio.right, audio.right + audio.numFrames, right.begin());

    for (int start = 0; start < total; start += simulationBlock)
    {
        const auto n = std::min (simulationBlock, total - start);
        float* channels[] = { left.data() + start, right.data() + start };
        chain.process (channels, n);
    }

    left.erase (left.begin(), left.begin() + latency);
    right.erase (right.begin(), right.begin() + latency);
    rightOut = std::move (right);
    return left;
}

LoudnessFit fitLoudness (const AudioView& audio, dsp::MasteringChain::Settings settings, const TargetSpec& target)
{
    LoudnessFit fit;
    const bool stereo = audio.right != nullptr;
    settings.limiterBypass = false;
    settings.limiter.ceilingDb = target.ceilingDbtp;
    settings.limiter.releaseMs = target.limiterReleaseMs;
    settings.outputGainDb = 0.0;

    std::vector<float> outLeft, outRight;
    double lastRange = 0.0;
    const auto measure = [&] (double drive)
    {
        settings.limiter.driveDb = drive;
        outLeft = simulate (audio, settings, outRight);
        ++fit.passes;
        const auto m = measureOutput (outLeft, outRight, audio.sampleRate, stereo);
        lastRange = m.range;
        return m.integrated;
    };

    double drive = 0.0;
    double loudness = measure (drive);
    if (! std::isfinite (loudness))
    {
        fit.reachable = false;
        fit.resultLufs = loudness;
        fit.sentence = "Leaving the limiter alone because the learned audio is too quiet to measure.";
        return fit;
    }

    if (loudness > target.integratedLufs - fitToleranceLu)
    {
        fit.outputGainDb = std::clamp (target.integratedLufs - loudness, dsp::MasteringChain::minOutputGainDb, 0.0);
        fit.resultLufs = loudness + fit.outputGainDb;
    }
    else
    {
        double previousDrive = drive;
        double previousLoudness = loudness;
        drive = std::clamp (target.integratedLufs - loudness, 0.0, maxDriveDb);
        loudness = measure (drive);

        while (fit.passes < maxFitPasses && std::abs (loudness - target.integratedLufs) > fitToleranceLu)
        {
            double slope = std::abs (drive - previousDrive) > 1.0e-6 ? (loudness - previousLoudness) / (drive - previousDrive) : 1.0;
            slope = std::max (slope, 0.05);
            const double next = std::clamp (drive + (target.integratedLufs - loudness) / slope, 0.0, maxDriveDb);
            if (std::abs (next - drive) < 1.0e-4)
                break;
            previousDrive = drive;
            previousLoudness = loudness;
            drive = next;
            loudness = measure (drive);
        }
        fit.resultLufs = loudness;
    }

    fit.driveDb = drive;
    fit.resultRangeLu = lastRange;
    fit.reachable = std::abs (fit.resultLufs - target.integratedLufs) <= reachToleranceLu;

    const dsp::ReferenceTruePeak reference;
    const float* channels[] = { outLeft.data(), outRight.data() };
    fit.resultTruePeakDbtp = reference.peakDbtp (channels, stereo ? 2 : 1, static_cast<int> (outLeft.size())) + fit.outputGainDb;

    char text[256];
    if (! fit.reachable && fit.resultLufs < target.integratedLufs)
        std::snprintf (text, sizeof (text), "The limiter can add at most %.0f dB, so the result only reaches %.1f LUFS instead of %.1f LUFS.",
                       maxDriveDb, fit.resultLufs, target.integratedLufs);
    else if (fit.outputGainDb < 0.0)
        std::snprintf (text, sizeof (text),
                       "Turning the output down %.1f dB because the mix is already louder than %.1f LUFS; the limiter just guards the "
                       "%.1f dBTP ceiling.",
                       -fit.outputGainDb, target.integratedLufs, target.ceilingDbtp);
    else
        std::snprintf (text, sizeof (text), "Driving the limiter %.1f dB so the result reaches %.1f LUFS without going over %.1f dBTP.",
                       fit.driveDb, target.integratedLufs, target.ceilingDbtp);
    fit.sentence = text;
    return fit;
}

int Suggestion::tickedRows() const
{
    int count = 0;
    for (const auto& row : rows)
        count += ticks[static_cast<size_t> (row.kind)] ? 1 : 0;
    return count;
}

std::vector<Row> buildRows (const Suggestion& s)
{
    using dsp::Equaliser;
    const auto& t = spec (s.target);
    std::vector<Row> rows;

    static constexpr const char* titles[] = { "EQ \xc2\xb7 low shelf", "EQ \xc2\xb7 low-mid bell", "EQ \xc2\xb7 mid bell",
                                              "EQ \xc2\xb7 high shelf" };
    for (int b = 0; b < Equaliser::numBands; ++b)
    {
        const auto idx = static_cast<size_t> (b);
        const auto& band = s.eq.bands[idx];
        if (std::fpclassify (band.gainDb) == FP_ZERO)
            continue;

        const double diff = std::abs (s.eq.differencesDb[idx]);
        const bool tooMuch = s.eq.differencesDb[idx] > 0.0;
        std::string reason;
        switch (b)
        {
            case Equaliser::lowShelf:
                reason = formatText ("The mix has %.1f dB %s bass than the %s reference.", diff, tooMuch ? "more" : "less", t.name);
                break;
            case Equaliser::bell1:
                reason = formatText ("The mix is %.1f dB %s than the %s reference around %s.", diff, tooMuch ? "boxier" : "thinner", t.name,
                                 frequencyText (band.frequency).c_str());
                break;
            case Equaliser::bell2:
                reason = formatText ("The mids are %.1f dB %s than the %s reference.", diff, tooMuch ? "more forward" : "more hollow", t.name);
                break;
            default:
                reason = formatText ("The top end is %.1f dB %s than the %s reference.", diff, tooMuch ? "brighter" : "darker", t.name);
                break;
        }
        rows.push_back ({ static_cast<RowKind> (b), titles[b],
                          formatText ("%+.1f dB @ %s", band.gainDb, frequencyText (band.frequency).c_str()), reason });
    }

    const auto& comp = s.compressor;
    std::string compReason;
    if (t.id == Target::gentle)
        compReason = "The Gentle target only allows light compression.";
    else if (comp.rangeLu < 5.0)
        compReason = formatText ("A %.1f LU loudness range is already even, so only light glue.", comp.rangeLu);
    else if (comp.rangeLu < 9.0)
        compReason = formatText ("A %.1f LU loudness range suits gentle glue, not squashing.", comp.rangeLu);
    else
        compReason = formatText ("A %.1f LU loudness range is wide, so it gets firmer glue.", comp.rangeLu);
    rows.push_back ({ RowKind::compressor, "Glue compressor",
                      formatText ("%.1f:1 \xc2\xb7 ~%.0f dB GR", comp.settings.ratio, comp.reductionDb), compReason });

    const auto& fit = s.fit;
    const double change = fit.outputGainDb < 0.0 ? fit.outputGainDb : fit.driveDb;
    std::string limiterReason;
    if (! s.ticks[static_cast<size_t> (RowKind::limiter)])
        limiterReason = formatText ("Unticked: loudness is left alone, so the result is about %.1f LUFS.", fit.resultLufs);
    else if (! fit.reachable && fit.resultLufs < t.integratedLufs)
        limiterReason = formatText ("Only reaches %.1f LUFS; the limiter tops out at 24 dB of drive.", fit.resultLufs);
    else
        limiterReason = formatText ("Brings %.1f LUFS %s to %.0f and keeps peaks under %.1f dBTP.", s.inputLufs,
                                t.integratedLufs >= s.inputLufs ? "up" : "down", t.integratedLufs, t.ceilingDbtp);
    rows.push_back ({ RowKind::limiter, "Limiter", formatText ("%+.1f dB \xc2\xb7 ceiling %.1f", change, t.ceilingDbtp), limiterReason });
    return rows;
}

Suggestion suggest (const LearnedInput& learned, const AudioView& audio, Target target)
{
    const auto& t = spec (target);
    Suggestion s;
    s.target = target;

    const auto eq = suggestEq (learned.bandLevelsDb, t);
    s.settings.eq = eq.bands;
    s.settings.eqBypass = false;
    s.explanations = eq.sentences;

    const auto comp = suggestCompressor (learned.loudnessRangeLu, learned.integratedLufs, t);
    s.settings.compressor = comp.settings;
    s.settings.compressorBypass = false;
    s.explanations.push_back (comp.sentence);

    s.fit = fitLoudness (audio, s.settings, t);
    s.settings.limiterBypass = false;
    s.settings.limiter = { s.fit.driveDb, t.ceilingDbtp, t.limiterReleaseMs };
    s.settings.outputGainDb = s.fit.outputGainDb;
    s.explanations.push_back (s.fit.sentence);
    s.eq = eq;
    s.compressor = comp;
    s.inputLufs = learned.integratedLufs;
    s.rows = buildRows (s);
    return s;
}

Suggestion applyMask (const Suggestion& base, const Ticks& ticks, const AudioView& audio)
{
    using dsp::Equaliser;
    Suggestion s = base;
    s.ticks = ticks;
    for (int b = 0; b < Equaliser::numBands; ++b)
        if (! ticks[static_cast<size_t> (b)])
            s.settings.eq[static_cast<size_t> (b)].gainDb = 0.0;
    s.settings.compressorBypass = ! ticks[static_cast<size_t> (RowKind::compressor)];

    const auto& t = spec (s.target);
    if (ticks[static_cast<size_t> (RowKind::limiter)])
    {
        s.fit = fitLoudness (audio, s.settings, t);
        s.settings.limiterBypass = false;
        s.settings.limiter = { s.fit.driveDb, t.ceilingDbtp, t.limiterReleaseMs };
        s.settings.outputGainDb = s.fit.outputGainDb;
    }
    else
    {
        s.settings.limiterBypass = true;
        s.settings.limiter.driveDb = 0.0;
        s.settings.outputGainDb = 0.0;
        std::vector<float> right;
        const auto left = simulate (audio, s.settings, right);
        const bool stereo = audio.right != nullptr;
        const auto m = measureOutput (left, right, audio.sampleRate, stereo);
        const dsp::ReferenceTruePeak reference;
        const float* channels[] = { left.data(), right.data() };
        s.fit = {};
        s.fit.resultLufs = m.integrated;
        s.fit.resultRangeLu = m.range;
        s.fit.resultTruePeakDbtp = reference.peakDbtp (channels, stereo ? 2 : 1, static_cast<int> (left.size()));
        s.fit.reachable = std::abs (m.integrated - t.integratedLufs) <= 0.5;
        s.fit.passes = 1;
    }
    s.rows = buildRows (s);
    return s;
}
}
