// SPDX-License-Identifier: AGPL-3.0-or-later
#include "PluginEditor.h"
#include "PluginProcessor.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

TEST_CASE ("Editor opens, steps through every page and closes cleanly", "[ui][editor]")
{
    juce::ScopedJuceInitialiser_GUI init;
    MasteringWizardProcessor processor;
    processor.prepareToPlay (48000.0, 512);
    {
        MasteringWizardEditor editor (processor);
        CHECK (editor.getWidth() == 960);
        CHECK (editor.getHeight() == 640);
        CHECK (editor.currentStep() == 0);

        editor.goToStep (2);
        CHECK (editor.currentStep() == 0);

        editor.setAdvanced (true);
        CHECK (editor.showingAdvanced());
        editor.setAdvanced (false);

        mw::ui::UiState state;
        state.learned.valid = true;
        state.session.applied = true;
        for (int step = 0; step < 4; ++step)
            editor.showState (step, false, state);
        editor.showState (0, true, state);
    }
    CHECK_FALSE (processor.isPlayingA());
}

TEST_CASE ("Editor keeps a 3:2 aspect ratio within its size limits", "[ui][editor]")
{
    juce::ScopedJuceInitialiser_GUI init;
    MasteringWizardProcessor processor;
    MasteringWizardEditor editor (processor);
    auto* constrainer = editor.getConstrainer();
    REQUIRE (constrainer != nullptr);
    CHECK (constrainer->getFixedAspectRatio() == Catch::Approx (1.5));
    CHECK (constrainer->getMinimumWidth() == 800);
    CHECK (constrainer->getMaximumWidth() == 1440);

    for (const int width : { 800, 1200, 1440 })
    {
        juce::Rectangle<int> bounds (0, 0, width, width);
        constrainer->checkBounds (bounds, editor.getBounds(), juce::Desktop::getInstance().getDisplays().getTotalBounds (true), false, false,
                                  true, true);
        CHECK (bounds.getWidth() * 2 == bounds.getHeight() * 3);
        editor.setSize (bounds.getWidth(), bounds.getHeight());
        CHECK (editor.content().getTransform().mat00 == Catch::Approx (bounds.getWidth() / 960.0));
    }
}

TEST_CASE ("Editor restores the saved step and window size", "[ui][editor]")
{
    juce::ScopedJuceInitialiser_GUI init;
    MasteringWizardProcessor processor;
    processor.setWizardStep (1);
    processor.setEditorSize (1200, 800);
    MasteringWizardEditor editor (processor);
    CHECK (editor.getWidth() == 1200);
    CHECK (editor.getHeight() == 800);
    CHECK (editor.currentStep() == 1);
}

TEST_CASE ("Editor walks through Learn, Target, Review and Done with real data", "[ui][editor][flow]")
{
    juce::ScopedJuceInitialiser_GUI init;
    MasteringWizardProcessor processor;
    processor.prepareToPlay (48000.0, 512);
    MasteringWizardEditor editor (processor);

    processor.startLearn();
    juce::AudioBuffer<float> buffer (2, 512);
    juce::MidiBuffer midi;
    juce::Random rng (3);
    for (int second = 0; second < 5; ++second)
    {
        for (int block = 0; block < 94; ++block)
        {
            for (int ch = 0; ch < 2; ++ch)
                for (int i = 0; i < 512; ++i)
                    buffer.setSample (ch, i, (rng.nextFloat() * 2.0f - 1.0f) * 0.2f);
            processor.processBlock (buffer, midi);
        }
        juce::Thread::sleep (40);
    }
    juce::Thread::sleep (200);
    REQUIRE (processor.stopLearn());

    editor.goToStep (1);
    CHECK (editor.currentStep() == 1);
    CHECK (processor.session().step == 1);

    editor.goToStep (2);
    CHECK (editor.currentStep() == 2);
    const auto deadline = juce::Time::getMillisecondCounter() + 20000;
    while (processor.suggestionState().busy || ! processor.suggestionState().result)
    {
        REQUIRE (juce::Time::getMillisecondCounter() < deadline);
        juce::Thread::sleep (20);
    }

    editor.goToStep (3);
    CHECK (editor.currentStep() == 2);
    REQUIRE (processor.applySuggestions());
    editor.goToStep (3);
    CHECK (editor.currentStep() == 3);

    processor.setPlayingA (true);
    CHECK (processor.isPlayingA());
    editor.goToStep (0);
    CHECK_FALSE (processor.isPlayingA());
    CHECK (processor.session().step == 0);
}

TEST_CASE ("Header bypass button follows the bypass parameter and explains itself", "[ui][editor]")
{
    juce::ScopedJuceInitialiser_GUI init;
    MasteringWizardProcessor processor;
    mw::ui::Header header;
    juce::AudioProcessorValueTreeState::ButtonAttachment attachment (processor.getValueTreeState(), mw::params::bypass, header.bypass);

    CHECK_FALSE (header.isBypassed());
    CHECK (header.bypass.getTooltip() == mw::ui::PowerButton::offTooltip);

    processor.getValueTreeState().getParameter (mw::params::bypass)->setValueNotifyingHost (1.0f);
    CHECK (header.isBypassed());
    CHECK (header.bypass.getTooltip() == mw::ui::PowerButton::onTooltip);

    header.bypass.setToggleState (false, juce::sendNotificationSync);
    CHECK (processor.getValueTreeState().getRawParameterValue (mw::params::bypass)->load() < 0.5f);
}

TEST_CASE ("About overlay opens, shows the version and closes with Escape", "[ui][editor][about]")
{
    juce::ScopedJuceInitialiser_GUI init;
    MasteringWizardProcessor processor;
    MasteringWizardEditor editor (processor);
    CHECK_FALSE (editor.showingAbout());
    editor.showAbout();
    CHECK (editor.showingAbout());
    editor.hideAbout();
    CHECK_FALSE (editor.showingAbout());

    mw::ui::AboutOverlay overlay;
    overlay.setSize (960, 640);
    overlay.open();
    CHECK (overlay.keyPressed (juce::KeyPress (juce::KeyPress::escapeKey)));
    CHECK_FALSE (overlay.isVisible());

    CHECK (mw::ui::AboutOverlay::versionText() == "Version " + juce::String (JucePlugin_VersionString));
    CHECK (mw::ui::AboutOverlay::copyrightText() == juce::String (juce::CharPointer_UTF8 ("\xc2\xa9 2026 symb1ant")));
}

TEST_CASE ("Header About button opens the overlay and fits beside the other controls", "[ui][editor][about]")
{
    juce::ScopedJuceInitialiser_GUI init;
    mw::ui::Header header;
    header.setBounds (0, 0, mw::ui::sizes::width, mw::ui::sizes::headerHeight);
    CHECK (header.tabs.getRight() < header.advanced.getX());
    CHECK (header.advanced.getRight() <= header.about.getX());
    CHECK (header.about.getRight() <= header.bypass.getX());

    MasteringWizardProcessor processor;
    MasteringWizardEditor editor (processor);
    juce::Button* button = nullptr;
    for (auto* child : editor.content().getChildren())
        if (auto* editorHeader = dynamic_cast<mw::ui::Header*> (child))
            button = &editorHeader->about;
    REQUIRE (button != nullptr);
    REQUIRE (button->onClick != nullptr);
    button->onClick();
    CHECK (editor.showingAbout());
}
