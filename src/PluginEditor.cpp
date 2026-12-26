// SPDX-License-Identifier: AGPL-3.0-or-later
#include "PluginEditor.h"

using namespace mw::ui;

MasteringWizardEditor::MasteringWizardEditor (MasteringWizardProcessor& p)
    : AudioProcessorEditor (p),
      wizard (p),
      advancedPage (p.getValueTreeState())
{
    setLookAndFeel (&lookAndFeel);

    actions.goToStep = [this] (int s) { goToStep (s); };
    actions.toggleLearn = [this]
    {
        if (wizard.isLearning())
            wizard.stopLearn();
        else
            wizard.startLearn();
    };
    actions.selectTarget = [this] (mw::wizard::Target t)
    {
        auto* param = wizard.getValueTreeState().getParameter (mw::params::wizardTarget);
        param->beginChangeGesture();
        param->setValueNotifyingHost (param->convertTo0to1 (static_cast<float> (t)));
        param->endChangeGesture();
    };
    actions.changeTicks = [this] (const mw::wizard::Ticks& ticks) { wizard.requestRefit (ticks); };
    actions.apply = [this]
    {
        if (wizard.applySuggestions())
            goToStep (3);
    };
    actions.playA = [this] (bool a) { wizard.setPlayingA (a); };
    actions.startAgain = [this]
    {
        wizard.resetWizard();
        suggestedForSeconds = -1.0;
        goToStep (0);
    };

    addAndMakeVisible (contentArea);
    contentArea.addAndMakeVisible (header);
    contentArea.addAndMakeVisible (footer);
    for (auto* page : std::initializer_list<Component*> { &learnPage, &targetPage, &reviewPage, &donePage, &advancedPage })
        contentArea.addChildComponent (page);

    contentArea.addChildComponent (about);

    header.about.onClick = [this] { showAbout(); };
    header.tabs.onSelect = [this] (int s) { goToStep (s); };
    header.advanced.onClick = [this] { setAdvanced (header.advanced.getToggleState()); };
    bypassAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (p.getValueTreeState(), mw::params::bypass,
                                                                                               header.bypass);

    contentArea.setBounds (0, 0, sizes::width, sizes::height);
    about.setBounds (contentArea.getLocalBounds());
    header.setBounds (0, 0, sizes::width, sizes::headerHeight);
    footer.setBounds (0, sizes::height - sizes::footerHeight, sizes::width, sizes::footerHeight);
    const auto body = juce::Rectangle<int> (0, sizes::headerHeight, sizes::width, sizes::height - sizes::headerHeight - sizes::footerHeight);
    for (auto* page : std::initializer_list<Component*> { &learnPage, &targetPage, &reviewPage, &donePage, &advancedPage })
        page->setBounds (body);

    const auto session = wizard.session();
    step = juce::jlimit (0, 3, session.step);
    if (step == 3 && ! session.applied)
        step = 0;

    setResizable (true, true);
    setResizeLimits (sizes::minWidth, sizes::minWidth * sizes::height / sizes::width, sizes::maxWidth,
                     sizes::maxWidth * sizes::height / sizes::width);
    getConstrainer()->setFixedAspectRatio (static_cast<double> (sizes::width) / sizes::height);
    const auto width = session.editorWidth >= sizes::minWidth ? juce::jmin (session.editorWidth, sizes::maxWidth) : sizes::width;
    setSize (width, width * sizes::height / sizes::width);

    refresh (collectState());
    if (step == 2)
        requestSuggestionsIfNeeded();
    startTimerHz (30);
}

MasteringWizardEditor::~MasteringWizardEditor()
{
    stopTimer();
    wizard.setPlayingA (false);
    bypassAttachment.reset();
    setLookAndFeel (nullptr);
}

void MasteringWizardEditor::paint (juce::Graphics& g)
{
    g.fillAll (colours::ink);
}

void MasteringWizardEditor::resized()
{
    const float scale = static_cast<float> (getWidth()) / static_cast<float> (sizes::width);
    contentArea.setTransform (juce::AffineTransform::scale (scale));
    wizard.setEditorSize (getWidth(), getHeight());
}

Page& MasteringWizardEditor::currentPage()
{
    switch (step)
    {
        case 1: return targetPage;
        case 2: return reviewPage;
        case 3: return donePage;
        default: return learnPage;
    }
}

std::array<bool, StepTabs::numSteps> MasteringWizardEditor::reachable (const UiState& s) const
{
    const bool learned = s.learned.valid && ! s.learning;
    return { true, learned, learned, s.session.applied };
}

void MasteringWizardEditor::requestSuggestionsIfNeeded()
{
    const auto state = wizard.suggestionState();
    const auto learned = wizard.getLearned();
    const bool fresh = state.result && state.result->target == wizard.selectedTarget()
                       && std::abs (suggestedForSeconds - learned.values.seconds) < 1.0e-9
                       && std::abs (suggestedForLufs - learned.values.integrated) < 1.0e-9;
    if (fresh || state.busy)
        return;

    using Request = MasteringWizardProcessor::SuggestionRequest;
    switch (wizard.requestSuggestions())
    {
        case Request::started:
            notice = Notice::none;
            suggestedForLufs = learned.values.integrated;
            suggestedForSeconds = learned.values.seconds;
            break;
        case Request::nothingLearned: notice = Notice::nothingLearned; break;
        case Request::learnAgain: notice = Notice::learnAgain; break;
        case Request::busy: break;
    }
}

void MasteringWizardEditor::goToStep (int newStep)
{
    const auto state = collectState();
    newStep = juce::jlimit (0, 3, newStep);
    if (! reachable (state)[static_cast<size_t> (newStep)])
        return;

    if (step == 3 && newStep != 3)
        wizard.setPlayingA (false);
    step = newStep;
    wizard.setWizardStep (step);
    if (step == 2)
        requestSuggestionsIfNeeded();
    if (advanced)
        setAdvanced (false);
    refresh (collectState());
}

void MasteringWizardEditor::setAdvanced (bool show)
{
    advanced = show;
    header.advanced.setToggleState (show, juce::dontSendNotification);
    refresh (collectState());
}

UiState MasteringWizardEditor::collectState() const
{
    UiState s;
    s.learning = wizard.isLearning();
    s.bypassed = wizard.getValueTreeState().getRawParameterValue (mw::params::bypass)->load() >= 0.5f;
    s.live = wizard.readLiveSnapshot();
    s.output = wizard.readOutputSnapshot();
    s.learnProgress = wizard.readLearnSnapshot();
    s.learned = wizard.getLearned();
    s.tonal = wizard.learnedTonal ({ mw::wizard::referenceTiltDbPerOctave });
    s.session = wizard.session();
    const auto suggestion = wizard.suggestionState();
    s.suggestionBusy = suggestion.busy;
    s.suggestion = suggestion.result;
    s.ab = wizard.abMatch();
    s.playingA = wizard.isPlayingA();
    s.target = wizard.selectedTarget();
    s.sampleRate = wizard.getSampleRate() > 0.0 ? wizard.getSampleRate() : 48000.0;
    s.latency = wizard.getLatencySamples();
    s.notice = notice;
    return s;
}

void MasteringWizardEditor::refresh (const UiState& state)
{
    auto& page = currentPage();
    for (auto* p : std::initializer_list<Page*> { &learnPage, &targetPage, &reviewPage, &donePage })
        p->setVisible (! advanced && p == &page);
    advancedPage.setVisible (advanced);

    header.tabs.setState (step, reachable (state));
    header.refreshBypass();
    page.update (state);
    footer.setSpec (page.footer (state));
}

void MasteringWizardEditor::showState (int newStep, bool showAdvanced, const UiState& state)
{
    snapshotMode = true;
    stopTimer();
    step = juce::jlimit (0, 3, newStep);
    advanced = showAdvanced;
    header.advanced.setToggleState (showAdvanced, juce::dontSendNotification);
    refresh (state);
}

void MasteringWizardEditor::timerCallback()
{
    if (snapshotMode)
        return;
    wizard.pollLearn();
    refresh (collectState());
}
