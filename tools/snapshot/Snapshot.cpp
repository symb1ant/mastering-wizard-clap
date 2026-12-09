// SPDX-License-Identifier: AGPL-3.0-or-later
#include "PluginEditor.h"
#include "PluginProcessor.h"

#include <iostream>

namespace
{
mw::ui::UiState exampleState()
{
    mw::ui::UiState s;
    s.live.momentary = -10.9;
    s.live.integrated = -11.8;
    s.output.integrated = -11.8;
    s.learned.valid = true;
    s.learned.values.integrated = -11.8;
    s.learned.values.shortTermMax = -9.4;
    s.learned.values.truePeak = 0.6;
    s.learned.values.range = 6.2;
    s.learned.values.seconds = 42.0;
    s.tonal = mw::dsp::tonal::Report { { 1.0, 0.5, 3.0, 0.1, -1.2, -2.0 }, -0.6 };
    s.target = mw::wizard::Target::streaming;

    mw::wizard::Suggestion suggestion;
    suggestion.target = mw::wizard::Target::streaming;
    suggestion.rows = {
        { mw::wizard::RowKind::eqBell1, "EQ \xc2\xb7 low-mid bell", "-1.5 dB @ 400 Hz", "The mix is 3.0 dB boxier than the Streaming reference around 400 Hz." },
        { mw::wizard::RowKind::eqHighShelf, "EQ \xc2\xb7 high shelf", "+1.0 dB @ 10.0 kHz", "The top end is 2.0 dB darker than the Streaming reference." },
        { mw::wizard::RowKind::compressor, "Glue compressor", "2.0:1 \xc2\xb7 ~2 dB GR", "A 6.2 LU loudness range suits gentle glue, not squashing." },
        { mw::wizard::RowKind::limiter, "Limiter", "-2.2 dB \xc2\xb7 ceiling -1.0", "Brings -11.8 LUFS down to -14 and keeps peaks under -1.0 dBTP." },
    };
    s.suggestion = suggestion;

    s.session.applied = true;
    s.session.appliedRows = 4;
    s.session.totalRows = 4;
    s.session.afterLufs = -14.0;
    s.session.afterTruePeak = -1.0;
    s.session.afterRange = 5.4;
    s.ab.available = true;
    s.ab.gainDb = -2.2;
    s.ab.playsAtLufs = -14.0;
    s.latency = 112;
    return s;
}
}

int main (int argc, char* argv[])
{
    juce::ScopedJuceInitialiser_GUI init;
    const auto outDir = juce::File::getCurrentWorkingDirectory().getChildFile (argc > 1 ? argv[1] : "snapshots");
    outDir.createDirectory();

    MasteringWizardProcessor processor;
    MasteringWizardEditor editor (processor);
    editor.setSize (960, 640);

    const auto state = exampleState();
    const std::pair<const char*, std::pair<int, bool>> pages[] = {
        { "Learn", { 0, false } }, { "Target", { 1, false } }, { "Review", { 2, false } }, { "Done", { 3, false } }, { "Advanced", { 0, true } },
    };
    for (const auto& [name, page] : pages)
    {
        editor.showState (page.first, page.second, state);
        const auto image = editor.createComponentSnapshot (editor.getLocalBounds(), true, 2.0f);
        const auto file = outDir.getChildFile (juce::String (name) + ".png");
        file.deleteFile();
        juce::FileOutputStream stream (file);
        juce::PNGImageFormat png;
        if (! stream.openedOk() || ! png.writeImageToStream (image, stream))
        {
            std::cerr << "could not write " << file.getFullPathName() << "\n";
            return 1;
        }
        std::cout << "wrote " << file.getFullPathName() << "\n";
    }

    editor.showState (0, false, state);
    editor.showAbout();
    {
        const auto aboutImage = editor.createComponentSnapshot (editor.getLocalBounds(), true, 2.0f);
        const auto aboutFile = outDir.getChildFile ("About.png");
        aboutFile.deleteFile();
        juce::FileOutputStream aboutStream (aboutFile);
        juce::PNGImageFormat aboutPng;
        if (! aboutStream.openedOk() || ! aboutPng.writeImageToStream (aboutImage, aboutStream))
            return 1;
        std::cout << "wrote " << aboutFile.getFullPathName() << "\n";
    }
    editor.hideAbout();

    auto* bypass = processor.getValueTreeState().getParameter (mw::params::bypass);
    bypass->setValueNotifyingHost (1.0f);
    editor.showState (0, false, state);
    const auto image = editor.createComponentSnapshot (editor.getLocalBounds(), true, 2.0f);
    const auto file = outDir.getChildFile ("Bypassed.png");
    file.deleteFile();
    juce::FileOutputStream stream (file);
    juce::PNGImageFormat png;
    if (! stream.openedOk() || ! png.writeImageToStream (image, stream))
        return 1;
    std::cout << "wrote " << file.getFullPathName() << "\n";
    return 0;
}
