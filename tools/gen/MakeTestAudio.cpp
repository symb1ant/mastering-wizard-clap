// SPDX-License-Identifier: AGPL-3.0-or-later
#include "dsp/LoudnessMeter.h"
#include "dsp/PinkNoise.h"

#include <juce_audio_formats/juce_audio_formats.h>

#include <iostream>

namespace
{
constexpr double sampleRate = 48000.0;
constexpr double seconds = 20.0;
constexpr double targetLufs = -18.0;
constexpr double fadeSeconds = 0.01;
}

int main (int argc, char* argv[])
{
    if (argc != 2)
    {
        std::cerr << "usage: make_test_audio <out.wav>\n";
        return 2;
    }

    const auto numSamples = static_cast<int> (sampleRate * seconds);
    juce::AudioBuffer<float> buffer (2, numSamples);

    for (int ch = 0; ch < 2; ++ch)
    {
        mw::dsp::PinkNoise noise (static_cast<std::uint64_t> (ch + 1));
        auto* data = buffer.getWritePointer (ch);
        for (int i = 0; i < numSamples; ++i)
            data[i] = noise.nextSample();
    }

    const auto fadeSamples = static_cast<int> (sampleRate * fadeSeconds);
    buffer.applyGainRamp (0, fadeSamples, 0.0f, 1.0f);
    buffer.applyGainRamp (numSamples - fadeSamples, fadeSamples, 1.0f, 0.0f);

    mw::dsp::LoudnessMeter meter;
    meter.prepare (sampleRate, 2);
    meter.process (buffer.getArrayOfReadPointers(), numSamples);
    buffer.applyGain (static_cast<float> (std::pow (10.0, (targetLufs - meter.integratedLufs()) / 20.0)));

    if (buffer.getMagnitude (0, numSamples) >= 1.0f)
    {
        std::cerr << "generated signal clips\n";
        return 1;
    }

    const auto file = juce::File::getCurrentWorkingDirectory().getChildFile (juce::String::fromUTF8 (argv[1]));
    file.getParentDirectory().createDirectory();
    file.deleteFile();

    std::unique_ptr<juce::OutputStream> stream (file.createOutputStream().release());
    juce::WavAudioFormat wav;
    const auto options = juce::AudioFormatWriterOptions()
                             .withSampleRate (sampleRate)
                             .withNumChannels (2)
                             .withBitsPerSample (24);
    auto writer = stream != nullptr ? wav.createWriterFor (stream, options) : nullptr;
    if (writer == nullptr || ! writer->writeFromAudioSampleBuffer (buffer, 0, numSamples))
    {
        std::cerr << "could not write " << file.getFullPathName() << "\n";
        return 1;
    }

    std::cout << "wrote " << file.getFullPathName() << "\n";
    return 0;
}
