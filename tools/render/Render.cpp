// SPDX-License-Identifier: AGPL-3.0-or-later
#include "PluginProcessor.h"
#include "dsp/LoudnessMeter.h"
#include "dsp/ReferenceTruePeak.h"
#include "dsp/SpectrumAccumulator.h"
#include "dsp/TonalBalance.h"
#include "wizard/Suggestions.h"

#include <juce_audio_formats/juce_audio_formats.h>

#include <cmath>
#include <cstdio>
#include <iostream>
#include <limits>
#include <optional>
#include <utility>
#include <vector>

namespace
{
struct Options
{
    juce::File input;
    juce::File output;
    int blockSize = 512;
    float gainDb = 0.0f;
    bool expectNull = false;
    std::optional<double> expectGainDb;
    std::optional<double> expectCeilingDbtp;
    std::vector<std::pair<juce::String, float>> params;
    std::optional<mw::wizard::Target> wizardTarget;
    bool expectTarget = false;
};

struct Measurement
{
    double integrated = 0.0;
    double shortTermMax = 0.0;
    double momentaryMax = 0.0;
    double truePeak = 0.0;
    double range = 0.0;
    std::optional<mw::dsp::tonal::Report> tonal;
};

void printUsage()
{
    std::cerr << "usage: render <in.wav> <out.wav> [--block-size N] [--gain dB] [--param id=value ...]\n"
                 "              [--wizard streaming|loud|podcast|gentle] [--expect-target]\n"
                 "              [--expect-null] [--expect-gain dB] [--expect-ceiling dBTP]\n";
}

juce::File resolve (const juce::String& path)
{
    return juce::File::getCurrentWorkingDirectory().getChildFile (path);
}

std::optional<Options> parseArgs (const juce::StringArray& args)
{
    Options opts;
    juce::StringArray positional;
    for (int i = 0; i < args.size(); ++i)
    {
        const auto& a = args[i];
        const bool hasValue = i + 1 < args.size();
        if (a == "--block-size" && hasValue)
            opts.blockSize = args[++i].getIntValue();
        else if (a == "--gain" && hasValue)
            opts.gainDb = args[++i].getFloatValue();
        else if (a == "--expect-gain" && hasValue)
            opts.expectGainDb = args[++i].getDoubleValue();
        else if (a == "--expect-ceiling" && hasValue)
            opts.expectCeilingDbtp = args[++i].getDoubleValue();
        else if (a == "--param" && hasValue)
        {
            const auto assignment = args[++i];
            if (! assignment.containsChar ('='))
                return std::nullopt;
            opts.params.emplace_back (assignment.upToFirstOccurrenceOf ("=", false, false),
                                      assignment.fromFirstOccurrenceOf ("=", false, false).getFloatValue());
        }
        else if (a == "--wizard" && hasValue)
        {
            opts.wizardTarget = mw::wizard::targetFromKey (args[++i].toStdString());
            if (! opts.wizardTarget)
                return std::nullopt;
        }
        else if (a == "--expect-target")
            opts.expectTarget = true;
        else if (a == "--expect-null")
            opts.expectNull = true;
        else if (a.startsWith ("--"))
            return std::nullopt;
        else
            positional.add (a);
    }

    if (opts.expectTarget && ! opts.wizardTarget)
        return std::nullopt;
    if (positional.size() != 2 || opts.blockSize < 1 || opts.blockSize > 65536)
        return std::nullopt;

    opts.input = resolve (positional[0]);
    opts.output = resolve (positional[1]);
    return opts;
}

bool readWav (const juce::File& file, juce::AudioBuffer<float>& buffer, double& sampleRate, int& bitDepth)
{
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));
    if (reader == nullptr)
        return false;
    buffer.setSize (static_cast<int> (reader->numChannels), static_cast<int> (reader->lengthInSamples));
    reader->read (&buffer, 0, buffer.getNumSamples(), 0, true, true);
    sampleRate = reader->sampleRate;
    bitDepth = static_cast<int> (reader->bitsPerSample);
    return true;
}

bool writeWav (const juce::File& file, const juce::AudioBuffer<float>& buffer, double sampleRate, int bitDepth)
{
    file.getParentDirectory().createDirectory();
    file.deleteFile();
    std::unique_ptr<juce::OutputStream> stream (file.createOutputStream().release());
    if (stream == nullptr)
        return false;
    juce::WavAudioFormat wav;
    const auto options = juce::AudioFormatWriterOptions()
                             .withSampleRate (sampleRate)
                             .withNumChannels (buffer.getNumChannels())
                             .withBitsPerSample (bitDepth)
                             .withSampleFormat (bitDepth == 32 ? juce::AudioFormatWriterOptions::SampleFormat::floatingPoint
                                                               : juce::AudioFormatWriterOptions::SampleFormat::integral);
    auto writer = wav.createWriterFor (stream, options);
    return writer != nullptr && writer->writeFromAudioSampleBuffer (buffer, 0, buffer.getNumSamples());
}

Measurement measure (const juce::AudioBuffer<float>& buffer, double sampleRate)
{
    mw::dsp::LoudnessMeter meter;
    meter.prepare (sampleRate, buffer.getNumChannels());
    meter.process (buffer.getArrayOfReadPointers(), buffer.getNumSamples());
    Measurement m;
    m.integrated = meter.integratedLufs();
    m.shortTermMax = meter.shortTermMaxLufs();
    m.momentaryMax = meter.momentaryMaxLufs();
    m.truePeak = meter.truePeakDbtp();
    m.range = meter.loudnessRangeLu();

    mw::dsp::SpectrumAccumulator spectrum;
    spectrum.prepare (sampleRate);
    spectrum.push (buffer.getReadPointer (0), buffer.getNumChannels() > 1 ? buffer.getReadPointer (1) : nullptr, buffer.getNumSamples());
    if (const auto levels = mw::dsp::tonal::levelsFromEnergies (spectrum.bandEnergies()))
        m.tonal = mw::dsp::tonal::compare (*levels, mw::dsp::tonal::ReferenceCurve {});
    return m;
}

int render (MasteringWizardProcessor& processor, juce::AudioBuffer<float>& buffer, double sampleRate, int blockSize)
{
    const auto channels = buffer.getNumChannels();
    const auto layout = channels == 1 ? juce::AudioChannelSet::mono() : juce::AudioChannelSet::stereo();
    juce::AudioProcessor::BusesLayout buses;
    buses.inputBuses.add (layout);
    buses.outputBuses.add (layout);
    processor.setBusesLayout (buses);
    processor.setRateAndBufferSizeDetails (sampleRate, blockSize);
    processor.setNonRealtime (true);
    processor.prepareToPlay (sampleRate, blockSize);

    const auto latency = processor.getLatencySamples();
    const auto length = buffer.getNumSamples();
    juce::AudioBuffer<float> padded (channels, length + latency);
    padded.clear();
    for (int ch = 0; ch < channels; ++ch)
        padded.copyFrom (ch, 0, buffer, ch, 0, length);

    juce::MidiBuffer midi;
    for (int start = 0; start < padded.getNumSamples(); start += blockSize)
    {
        const auto n = std::min (blockSize, padded.getNumSamples() - start);
        juce::AudioBuffer<float> block (padded.getArrayOfWritePointers(), channels, start, n);
        processor.processBlock (block, midi);
    }
    processor.releaseResources();

    for (int ch = 0; ch < channels; ++ch)
        buffer.copyFrom (ch, 0, padded, ch, latency, length);
    return latency;
}

std::string fmt (double value, const char* unit)
{
    if (! std::isfinite (value))
        return "-inf " + std::string (unit);
    char text[32];
    std::snprintf (text, sizeof (text), "%.2f %s", value, unit);
    return text;
}

void printRow (const char* label, double in, double out, const char* unit, const char* deltaUnit)
{
    char line[128];
    const auto delta = std::isfinite (in) && std::isfinite (out) ? fmt (out - in, deltaUnit) : std::string ("n/a");
    std::snprintf (line, sizeof (line), "%-22s %14s %14s %14s\n", label, fmt (in, unit).c_str(), fmt (out, unit).c_str(), delta.c_str());
    std::cout << line;
}

float maxAbsDiff (const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b)
{
    float diff = 0.0f;
    for (int ch = 0; ch < a.getNumChannels(); ++ch)
        for (int i = 0; i < a.getNumSamples(); ++i)
            diff = std::max (diff, std::abs (a.getSample (ch, i) - b.getSample (ch, i)));
    return diff;
}
}

int main (int argc, char* argv[])
{
    juce::ScopedJuceInitialiser_GUI init;

    juce::StringArray args;
    for (int i = 1; i < argc; ++i)
        args.add (juce::String::fromUTF8 (argv[i]));

    auto opts = parseArgs (args);
    if (! opts)
    {
        printUsage();
        return 2;
    }

    juce::AudioBuffer<float> buffer;
    double sampleRate = 0.0;
    int bitDepth = 24;
    if (! readWav (opts->input, buffer, sampleRate, bitDepth))
    {
        std::cerr << "could not read " << opts->input.getFullPathName() << "\n";
        return 1;
    }
    if (buffer.getNumChannels() < 1 || buffer.getNumChannels() > 2)
    {
        std::cerr << "only mono or stereo input is supported\n";
        return 1;
    }

    const juce::AudioBuffer<float> original (buffer);

    MasteringWizardProcessor processor;
    auto* gain = processor.getValueTreeState().getParameter (MasteringWizardProcessor::gainParamId);
    gain->setValueNotifyingHost (gain->convertTo0to1 (opts->gainDb));

    for (const auto& [id, value] : opts->params)
    {
        auto* param = processor.getValueTreeState().getParameter (id);
        if (param == nullptr)
        {
            std::cerr << "unknown parameter: " << id << "\n";
            return 2;
        }
        param->setValueNotifyingHost (param->convertTo0to1 (value));
    }

    std::optional<mw::wizard::Suggestion> suggestion;
    if (opts->wizardTarget)
    {
        mw::dsp::LoudnessMeter meter;
        meter.prepare (sampleRate, original.getNumChannels());
        meter.process (original.getArrayOfReadPointers(), original.getNumSamples());

        mw::dsp::SpectrumAccumulator spectrum;
        spectrum.prepare (sampleRate);
        const bool stereo = original.getNumChannels() > 1;
        spectrum.push (original.getReadPointer (0), stereo ? original.getReadPointer (1) : nullptr, original.getNumSamples());

        mw::wizard::LearnedInput learned;
        learned.integratedLufs = meter.integratedLufs();
        learned.loudnessRangeLu = meter.loudnessRangeLu();
        learned.bandLevelsDb = mw::dsp::tonal::levelsFromEnergies (spectrum.bandEnergies());

        const mw::wizard::AudioView view { sampleRate, original.getReadPointer (0), stereo ? original.getReadPointer (1) : nullptr,
                                           original.getNumSamples() };
        suggestion = mw::wizard::suggest (learned, view, *opts->wizardTarget);
        processor.applySettings (suggestion->settings);
    }

    const auto latency = render (processor, buffer, sampleRate, opts->blockSize);

    if (! writeWav (opts->output, buffer, sampleRate, bitDepth))
    {
        std::cerr << "could not write " << opts->output.getFullPathName() << "\n";
        return 1;
    }

    const auto in = measure (original, sampleRate);
    const auto out = measure (buffer, sampleRate);
    const auto diff = maxAbsDiff (original, buffer);

    std::cout << "input:  " << opts->input.getFullPathName() << "\n"
              << "output: " << opts->output.getFullPathName() << "\n"
              << buffer.getNumChannels() << " ch, " << sampleRate << " Hz, " << bitDepth << "-bit, "
              << buffer.getNumSamples() << " samples, block size " << opts->blockSize << ", gain " << opts->gainDb << " dB, latency "
              << latency << " samples (compensated)\n";
    for (const auto& [id, value] : opts->params)
        std::cout << "param " << id << " = " << value << "\n";
    if (suggestion)
    {
        const auto& t = mw::wizard::spec (suggestion->target);
        std::cout << "\nwizard target: " << t.name << " (" << t.integratedLufs << " LUFS, " << t.ceilingDbtp << " dBTP), "
                  << suggestion->fit.passes << " simulation passes\n";
        for (const auto& line : suggestion->explanations)
            std::cout << "  - " << line << "\n";
    }
    std::cout << "\n";

    char header[128];
    std::snprintf (header, sizeof (header), "%-22s %14s %14s %14s\n", "", "input", "output", "delta");
    std::cout << header;
    printRow ("Integrated", in.integrated, out.integrated, "LUFS", "LU");
    printRow ("Short-term max", in.shortTermMax, out.shortTermMax, "LUFS", "LU");
    printRow ("Momentary max", in.momentaryMax, out.momentaryMax, "LUFS", "LU");
    printRow ("True peak", in.truePeak, out.truePeak, "dBTP", "dB");
    printRow ("Loudness range", in.range, out.range, "LU", "LU");

    std::cout << "\nTonal balance vs pink reference\n";
    const auto nan = std::numeric_limits<double>::quiet_NaN();
    for (size_t b = 0; b < mw::dsp::tonal::numBands; ++b)
        printRow (mw::dsp::tonal::bands[b].name, in.tonal ? in.tonal->differenceDb[b] : nan,
                  out.tonal ? out.tonal->differenceDb[b] : nan, "dB", "dB");
    printRow ("Tilt", in.tonal ? in.tonal->tiltDbPerOctave : nan, out.tonal ? out.tonal->tiltDbPerOctave : nan, "dB/oct", "dB/oct");
    std::cout << "\nmax abs sample diff: " << diff << "\n";

    if (suggestion && opts->expectTarget && ! opts->expectCeilingDbtp)
        opts->expectCeilingDbtp = mw::wizard::spec (suggestion->target).ceilingDbtp;

    double referencePeak = 0.0;
    if (opts->expectCeilingDbtp)
    {
        const mw::dsp::ReferenceTruePeak reference;
        referencePeak = reference.peakDbtp (buffer.getArrayOfReadPointers(), buffer.getNumChannels(), buffer.getNumSamples());
        std::cout << "output true peak (16x reference): " << fmt (referencePeak, "dBTP") << ", ceiling " << fmt (*opts->expectCeilingDbtp, "dBTP") << "\n";
    }

    int status = 0;
    if (opts->expectNull && diff > 0.0f)
    {
        std::cerr << "FAIL: expected bit-exact output, max diff " << diff << "\n";
        status = 1;
    }
    if (opts->expectGainDb)
    {
        const auto measured = out.integrated - in.integrated;
        if (! std::isfinite (measured) || std::abs (measured - *opts->expectGainDb) > 0.05)
        {
            std::cerr << "FAIL: expected integrated delta " << *opts->expectGainDb << " LU, measured " << measured << "\n";
            status = 1;
        }
    }
    if (opts->expectCeilingDbtp && referencePeak > *opts->expectCeilingDbtp)
    {
        std::cerr << "FAIL: output true peak " << referencePeak << " dBTP exceeds ceiling " << *opts->expectCeilingDbtp << " dBTP\n";
        status = 1;
    }
    if (suggestion && opts->expectTarget)
    {
        const auto goal = mw::wizard::spec (suggestion->target).integratedLufs;
        const auto error = out.integrated - goal;
        std::cout << "target loudness " << fmt (goal, "LUFS") << ", result " << fmt (out.integrated, "LUFS") << " (off by "
                  << fmt (error, "LU") << ")\n";
        if (! std::isfinite (error) || std::abs (error) > 0.5)
        {
            std::cerr << "FAIL: result is more than 0.5 LU from the target\n";
            status = 1;
        }
    }
    if (status == 0 && (opts->expectNull || opts->expectGainDb || opts->expectCeilingDbtp || opts->expectTarget))
        std::cout << "PASS\n";
    return status;
}
