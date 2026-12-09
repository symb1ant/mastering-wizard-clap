// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "PluginProcessor.h"
#include "ui/AboutOverlay.h"
#include "ui/Chrome.h"
#include "ui/WizardLookAndFeel.h"

class MasteringWizardEditor final : public juce::AudioProcessorEditor,
                                    private juce::Timer
{
public:
    explicit MasteringWizardEditor (MasteringWizardProcessor&);
    ~MasteringWizardEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    int currentStep() const noexcept { return step; }
    bool showingAdvanced() const noexcept { return advanced; }
    void goToStep (int newStep);
    void setAdvanced (bool show);
    void showState (int newStep, bool showAdvanced, const mw::ui::UiState& state);
    void showAbout() { about.open(); }
    void hideAbout() { about.close(); }
    bool showingAbout() const { return about.isVisible(); }
    juce::Component& content() noexcept { return contentArea; }

private:
    void timerCallback() override;
    mw::ui::UiState collectState() const;
    void refresh (const mw::ui::UiState& state);
    mw::ui::Page& currentPage();
    std::array<bool, mw::ui::StepTabs::numSteps> reachable (const mw::ui::UiState& state) const;
    void requestSuggestionsIfNeeded();

    MasteringWizardProcessor& wizard;
    mw::ui::WizardLookAndFeel lookAndFeel;
    mw::ui::WizardActions actions;

    juce::Component contentArea;
    mw::ui::Header header;
    mw::ui::Footer footer;
    mw::ui::LearnPage learnPage { actions };
    mw::ui::TargetPage targetPage { actions };
    mw::ui::ReviewPage reviewPage { actions };
    mw::ui::DonePage donePage { actions };
    mw::ui::AdvancedPage advancedPage;
    mw::ui::AboutOverlay about;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> bypassAttachment;
    juce::TooltipWindow tooltips { this, 500 };

    int step = 0;
    bool advanced = false;
    mw::ui::Notice notice = mw::ui::Notice::none;
    double suggestedForLufs = 0.0;
    double suggestedForSeconds = -1.0;
    bool snapshotMode = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MasteringWizardEditor)
};
