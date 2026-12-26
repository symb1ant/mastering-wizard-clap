// SPDX-License-Identifier: AGPL-3.0-or-later
#include "ui/Pages.h"

#include "Parameters.h"
#include "ui/Format.h"

namespace mw::ui
{
namespace
{
constexpr int pad = sizes::sidePadding;

void drawTitle (juce::Graphics& g, juce::Rectangle<int>& area, const juce::String& title, const juce::String& subtitle)
{
    g.setColour (colours::bone);
    g.setFont (titleFont());
    g.drawText (title, area.removeFromTop (34), juce::Justification::centredLeft, false);
    area.removeFromTop (6);
    g.setColour (colours::fog);
    g.setFont (font (Face::interRegular, 14.0f));
    g.drawText (subtitle, area.removeFromTop (20), juce::Justification::centredLeft, true);
}

juce::String statusLine (const UiState& s)
{
    return "IN " + number (s.live.integrated, 1) + " LUFS" + dot() + "OUT " + number (s.output.integrated, 1) + " LUFS";
}

juce::String rateText (double sampleRate)
{
    const auto khz = sampleRate / 1000.0;
    return juce::String (khz, std::abs (khz - std::round (khz)) < 0.05 ? 0 : 1) + " kHz";
}

std::array<bool, 6> correctedBands (const wizard::Suggestion& s, const wizard::Ticks& ticks)
{
    std::array<bool, 6> corrected {};
    for (const auto& row : s.rows)
    {
        if (! ticks[static_cast<size_t> (row.kind)])
            continue;
        switch (row.kind)
        {
            case wizard::RowKind::eqLowShelf: corrected[0] = corrected[1] = true; break;
            case wizard::RowKind::eqBell1: corrected[2] = true; break;
            case wizard::RowKind::eqBell2: corrected[3] = true; break;
            case wizard::RowKind::eqHighShelf: corrected[4] = corrected[5] = true; break;
            case wizard::RowKind::compressor:
            case wizard::RowKind::limiter: break;
        }
    }
    return corrected;
}
}

LearnPage::LearnPage (WizardActions& a) : actions (a)
{
    addAndMakeVisible (learnButton);
    learnButton.onClick = [this] { actions.toggleLearn(); };
    for (auto* c : { &integrated, &shortTermMax, &truePeak, &range })
        addAndMakeVisible (*c);
    addAndMakeVisible (meter);
}

void LearnPage::update (const UiState& s)
{
    const bool learned = s.learned.valid;
    if (s.learning)
    {
        learnButton.setState (true, duration (s.learnProgress.seconds));
        hint = "Listening. Learn stops on its own once it has heard enough, or press Stop.";
    }
    else
    {
        learnButton.setState (false, learned ? "Learned " + duration (s.learned.values.seconds) : "Ready");
        hint = learned ? "Press Learn again to replace these results, or go on to choose a target."
                       : "Press Learn and play the loudest part of your track. Learn stops on its own once it has heard enough.";
    }

    const auto& values = s.learning ? s.learnProgress : s.learned.values;
    const bool show = s.learning || learned;
    integrated.setValue (show ? number (values.integrated, 1) : dash());
    shortTermMax.setValue (show ? number (values.shortTermMax, 1) : dash());
    truePeak.setValue (show ? number (values.truePeak, 1, true) : dash());
    range.setValue (show && values.seconds > 3.0 ? number (values.range, 1) : dash());

    targetLufs = wizard::spec (s.target).integratedLufs;
    meter.setValues (s.live.momentary, targetLufs);
    momentaryText = number (s.live.momentary, 1) + " LUFS";
    repaint();
}

FooterSpec LearnPage::footer (const UiState& s)
{
    FooterSpec f;
    f.leftStatus = statusLine (s) + dot() + rateText (s.sampleRate);
    f.rightButton = "Next: choose target";
    f.rightEnabled = s.learned.valid && ! s.learning;
    f.onRight = [this] { actions.goToStep (1); };
    return f;
}

void LearnPage::resized()
{
    auto area = getLocalBounds().reduced (pad, 36);
    auto left = area.removeFromLeft (320);
    area.removeFromLeft (40);

    const int columnHeight = 240 + 20 + 42;
    auto column = left.withSizeKeepingCentre (320, columnHeight);
    learnButton.setBounds (column.removeFromTop (240).withSizeKeepingCentre (240, 240));

    auto right = area;
    right.removeFromTop (34 + 6 + 20 + 20);
    auto grid = right.removeFromTop (96 * 2 + 12);
    const int cardWidth = (grid.getWidth() - 12) / 2;
    auto top = grid.removeFromTop (96);
    integrated.setBounds (top.removeFromLeft (cardWidth));
    shortTermMax.setBounds (top.removeFromRight (cardWidth));
    grid.removeFromTop (12);
    truePeak.setBounds (grid.removeFromLeft (cardWidth));
    range.setBounds (grid.removeFromRight (cardWidth));

    right.removeFromTop (20 + 16 + 8);
    meter.setBounds (right.removeFromTop (24));
}

void LearnPage::paint (juce::Graphics& g)
{
    auto area = getLocalBounds().reduced (pad, 36);
    auto left = area.removeFromLeft (320);
    area.removeFromLeft (40);

    auto hintArea = left.withSizeKeepingCentre (320, 302).withTrimmedTop (260).withSizeKeepingCentre (280, 42);
    g.setColour (colours::fog);
    g.setFont (font (Face::interRegular, 14.0f));
    g.drawFittedText (hint, hintArea, juce::Justification::centredTop, 2, 1.0f);

    drawTitle (g, area, "Learn your mix", "Measured with ITU-R BS.1770 loudness and 4" + juce::String (juce::CharPointer_UTF8 ("\xc3\x97"))
                                              + " oversampled true peak.");

    const auto meterTop = meter.getY();
    const auto header = juce::Rectangle<int> (meter.getX(), meterTop - 8 - 16, meter.getWidth(), 16);
    g.setFont (font (Face::monoRegular, 12.0f));
    g.setColour (colours::fog);
    g.drawText ("MOMENTARY", header, juce::Justification::centredLeft, false);
    g.setColour (colours::bone);
    g.drawText (momentaryText, header, juce::Justification::centredRight, false);

    const juce::String labels[] = { number (-36.0, 0), number (-24.0, 0), number (targetLufs, 0) + " target", number (-6.0, 0), "0" };
    auto scale = juce::Rectangle<int> (meter.getX(), meter.getBottom() + 4, meter.getWidth(), 16);
    g.setFont (font (Face::monoRegular, 11.0f));
    g.setColour (colours::fog);
    const float step = static_cast<float> (scale.getWidth()) / 4.0f;
    for (int i = 0; i < 5; ++i)
    {
        const auto just = i == 0 ? juce::Justification::centredLeft
                        : i == 4 ? juce::Justification::centredRight
                                 : juce::Justification::centred;
        const float cx = static_cast<float> (scale.getX()) + step * static_cast<float> (i);
        auto r = i == 0   ? scale.withWidth (120)
               : i == 4   ? scale.withLeft (scale.getRight() - 120)
                          : juce::Rectangle<int> (juce::roundToInt (cx - 60.0f), scale.getY(), 120, scale.getHeight());
        g.drawText (labels[i], r, just, false);
    }
}

TargetPage::TargetPage (WizardActions& a) : actions (a)
{
    for (const auto& t : wizard::targets)
    {
        auto card = std::make_unique<TargetCard> (t);
        const auto id = t.id;
        card->onClick = [this, id] { actions.selectTarget (id); };
        addAndMakeVisible (*card);
        cards.push_back (std::move (card));
    }
}

void TargetPage::update (const UiState& s)
{
    for (size_t i = 0; i < cards.size(); ++i)
    {
        const auto& t = wizard::targets[i];
        const double change = s.learned.valid ? t.integratedLufs - s.learned.values.integrated : std::numeric_limits<double>::quiet_NaN();
        cards[i]->setState (t.id == s.target, change);
    }
    const auto mix = s.learned.valid ? number (s.learned.values.integrated, 1) + " LUFS" + dot() + number (s.learned.values.truePeak, 1, true)
                                           + " dBTP"
                                     : dash();
    if (mix != yourMix)
    {
        yourMix = mix;
        repaint();
    }
}

FooterSpec TargetPage::footer (const UiState&)
{
    FooterSpec f;
    f.leftButton = "Back";
    f.onLeft = [this] { actions.goToStep (0); };
    f.rightButton = "Next: review suggestions";
    f.onRight = [this] { actions.goToStep (2); };
    return f;
}

void TargetPage::resized()
{
    auto area = getLocalBounds().reduced (pad, 28);
    area.removeFromTop (60 + 16);
    const int cardWidth = (area.getWidth() - 12) / 2;
    constexpr int cardHeight = 122;
    for (size_t i = 0; i < cards.size(); ++i)
    {
        const int col = static_cast<int> (i % 2);
        const int row = static_cast<int> (i / 2);
        cards[i]->setBounds (area.getX() + col * (cardWidth + 12), area.getY() + row * (cardHeight + 12), cardWidth, cardHeight);
    }
}

void TargetPage::paint (juce::Graphics& g)
{
    auto area = getLocalBounds().reduced (pad, 28);
    auto header = area.removeFromTop (60);
    auto right = header.removeFromRight (360);
    drawTitle (g, header, "Choose a target", "Where will this track be played?");

    g.setFont (font (Face::monoRegular, 13.0f));
    g.setColour (colours::fog);
    g.drawText ("YOUR MIX", right.removeFromTop (38).removeFromBottom (20), juce::Justification::centredRight, false);
    g.setColour (colours::bone);
    g.drawText (yourMix, right.removeFromTop (22), juce::Justification::centredRight, false);
}

ReviewPage::ReviewPage (WizardActions& a) : actions (a)
{
    addAndMakeVisible (chart);
}

void ReviewPage::update (const UiState& s)
{
    const auto& t = wizard::spec (s.target);
    subtitle = "Target: " + juce::String (t.name) + ", " + number (t.integratedLufs, 0) + " LUFS, " + number (t.ceilingDbtp, 1)
               + " dBTP. Untick anything you don't want.";

    const bool matches = s.suggestion && s.suggestion->target == s.target;
    message = {};
    if (s.notice == Notice::learnAgain)
        message = "The learned audio isn't saved with the project. Go back to Learn and play the loudest part again.";
    else if (s.notice == Notice::nothingLearned)
        message = "Nothing learned yet. Go back to Learn first.";
    else if (! matches)
        message = "Working out suggestions...";

    const auto rowCount = matches ? s.suggestion->rows.size() : 0;
    if (rows.size() != rowCount)
    {
        rows.clear();
        for (size_t i = 0; i < rowCount; ++i)
        {
            auto row = std::make_unique<SuggestionRow>();
            addAndMakeVisible (*row);
            rows.push_back (std::move (row));
        }
        resized();
    }

    if (matches)
    {
        ticks = s.suggestion->ticks;
        for (size_t i = 0; i < rowCount; ++i)
        {
            const auto& row = s.suggestion->rows[i];
            const auto kind = row.kind;
            rows[i]->onToggle = [this, kind] (bool on)
            {
                auto next = ticks;
                next[static_cast<size_t> (kind)] = on;
                actions.changeTicks (next);
            };
            rows[i]->setRow (row, ticks[static_cast<size_t> (kind)], s.suggestionBusy);
        }
        chart.setValues (s.tonal ? std::optional (s.tonal->differenceDb) : std::nullopt, correctedBands (*s.suggestion, ticks));
    }
    else
    {
        chart.setValues (s.tonal ? std::optional (s.tonal->differenceDb) : std::nullopt, {});
    }
    repaint();
}

FooterSpec ReviewPage::footer (const UiState& s)
{
    FooterSpec f;
    f.leftButton = "Back";
    f.onLeft = [this] { actions.goToStep (1); };
    f.rightButton = "Apply suggestions";
    f.rightEnabled = s.suggestion && s.suggestion->target == s.target && ! s.suggestionBusy;
    f.onRight = [this] { actions.apply(); };
    return f;
}

void ReviewPage::resized()
{
    auto area = getLocalBounds().reduced (pad, 28);
    area.removeFromTop (60 + 16);
    auto left = area.removeFromLeft (300);
    area.removeFromLeft (24);

    auto card = left.reduced (18, 16);
    card.removeFromTop (14 + 10);
    chart.setBounds (card.removeFromTop (180 + 8 + 14));

    for (auto& row : rows)
    {
        row->setBounds (area.removeFromTop (58));
        area.removeFromTop (8);
    }
}

void ReviewPage::paint (juce::Graphics& g)
{
    auto area = getLocalBounds().reduced (pad, 28);
    auto header = area.removeFromTop (60);
    drawTitle (g, header, "Review suggestions", subtitle);
    area.removeFromTop (16);

    auto left = area.removeFromLeft (300);
    area.removeFromLeft (24);
    drawCard (g, left.toFloat(), false, 16.0f);
    auto card = left.reduced (18, 16);
    auto labels = card.removeFromTop (14);
    g.setFont (labelFont());
    g.setColour (colours::fog);
    g.drawText ("TONAL BALANCE", labels, juce::Justification::centredLeft, false);
    g.drawText ("vs target", labels, juce::Justification::centredRight, false);
    card.removeFromTop (10 + 180 + 8 + 14 + 10);
    g.setFont (font (Face::interRegular, 12.0f));
    g.drawFittedText ("Orange bands are the ones the wizard will correct. Blue line = target curve.", card.removeFromTop (36),
                      juce::Justification::topLeft, 2, 1.0f);

    if (message.isNotEmpty())
    {
        g.setColour (colours::fog);
        g.setFont (font (Face::interRegular, 14.0f));
        g.drawFittedText (message, area.removeFromTop (60), juce::Justification::topLeft, 3, 1.0f);
    }
}

DonePage::DonePage (WizardActions& a) : actions (a)
{
    addAndMakeVisible (ab);
    ab.onChange = [this] (bool playA) { actions.playA (playA); };
}

void DonePage::update (const UiState& s)
{
    const auto& session = s.session;
    const auto& t = wizard::spec (static_cast<wizard::Target> (juce::jlimit (0, 3, session.target)));
    const double miss = session.afterLufs - t.integratedLufs;
    if (! session.applied)
        title = "Nothing applied yet.";
    else if (std::abs (miss) <= 0.5)
        title = "Done. On target.";
    else if (miss < 0.0)
        title = "Done. " + number (-miss, 1) + " LU short of target.";
    else
        title = "Done. " + number (miss, 1) + " LU over target.";

    subtitle = juce::String (session.appliedRows) + " of " + juce::String (session.totalRows) + " suggestions applied for " + t.name
               + ". Keep tweaking in Advanced, or start again.";

    beforeValue = number (s.learned.values.integrated, 1);
    beforeDetails = number (s.learned.values.truePeak, 1, true) + " dBTP      LRA " + number (s.learned.values.range, 1) + " LU";
    afterValue = number (session.afterLufs, 1);
    afterDetails = number (session.afterTruePeak, 1, true) + " dBTP      LRA " + number (session.afterRange, 1) + " LU";

    ab.setPlayingA (s.playingA);
    ab.setEnabled (s.ab.available);
    if (! s.ab.available)
        abText = "Learn and apply suggestions first to compare.";
    else if (s.ab.cappedByDb > 0.05)
        abText = "A plays " + number (s.ab.cappedByDb, 1) + " dB quieter than B so its peaks stay under " + number (-1.0, 0) + " dBTP.";
    else
        abText = "Both versions play at " + number (s.ab.playsAtLufs, 1) + " LUFS, so you hear the tone and dynamics, not just the volume.";
    playing = s.playingA ? "PLAYING A" : "PLAYING B";
    repaint();
}

FooterSpec DonePage::footer (const UiState& s)
{
    FooterSpec f;
    f.leftButton = "Start again";
    f.onLeft = [this] { actions.startAgain(); };
    f.rightStatus = statusLine (s) + dot() + "LATENCY " + juce::String (s.latency) + " smp";
    return f;
}

void DonePage::resized()
{
    auto area = getLocalBounds().reduced (pad, 28);
    area.removeFromTop (60 + 20 + 145 + 20);
    auto bar = area.removeFromTop (88).reduced (20, 16);
    ab.setBounds (bar.removeFromLeft (202).withSizeKeepingCentre (202, 54));
}

void DonePage::paint (juce::Graphics& g)
{
    auto area = getLocalBounds().reduced (pad, 28);
    auto header = area.removeFromTop (60);
    drawTitle (g, header, title, subtitle);
    area.removeFromTop (20);

    auto cardsRow = area.removeFromTop (145);
    const int cardWidth = (cardsRow.getWidth() - 14) / 2;
    const auto drawResult = [&g] (juce::Rectangle<int> r, bool after, const juce::String& label, const juce::String& value,
                                  const juce::String& details)
    {
        drawCard (g, r.toFloat(), after, 16.0f);
        auto inner = r.reduced (20, 18);
        g.setFont (labelFont());
        g.setColour (after ? colours::ember : colours::fog);
        g.drawText (label, inner.removeFromTop (14), juce::Justification::centredLeft, false);
        inner.removeFromTop (8);
        drawValueWithUnit (g, inner.removeFromTop (54), value, "LUFS", font (Face::monoSemiBold, 40.0f), font (Face::monoRegular, 16.0f),
                           after ? colours::ember : colours::bone);
        inner.removeFromTop (8);
        g.setFont (font (Face::monoRegular, 13.0f));
        g.setColour (after ? colours::bone : colours::fog);
        g.drawText (details, inner.removeFromTop (18), juce::Justification::centredLeft, false);
    };
    drawResult (cardsRow.removeFromLeft (cardWidth), false, "BEFORE", beforeValue, beforeDetails);
    drawResult (cardsRow.removeFromRight (cardWidth), true, "AFTER", afterValue, afterDetails);

    area.removeFromTop (20);
    auto bar = area.removeFromTop (88);
    drawCard (g, bar.toFloat(), false, 16.0f);
    auto inner = bar.reduced (20, 16);
    inner.removeFromLeft (202 + 20);
    const auto playingWidth = 110;
    g.setFont (font (Face::monoRegular, 13.0f));
    g.setColour (colours::ember);
    g.drawText (playing, inner.removeFromRight (playingWidth), juce::Justification::centredRight, false);
    inner.removeFromRight (20);
    const auto bodyFont = font (Face::interRegular, 13.0f);
    juce::AttributedString body;
    body.append (abText, bodyFont, colours::fog);
    body.setLineSpacing (2.0f);
    juce::TextLayout layout;
    layout.createLayout (body, static_cast<float> (inner.getWidth()));
    const float blockHeight = 20.0f + 4.0f + layout.getHeight();
    auto text = inner.toFloat().withSizeKeepingCentre (static_cast<float> (inner.getWidth()), blockHeight);
    g.setColour (colours::bone);
    g.setFont (font (Face::interSemiBold, 15.0f));
    g.drawText ("Level-matched A/B", text.removeFromTop (20.0f), juce::Justification::centredLeft, false);
    text.removeFromTop (4.0f);
    layout.draw (g, text);
}

AdvancedPage::AdvancedPage (juce::AudioProcessorValueTreeState& state) : apvts (state)
{
    namespace p = mw::params;
    groups[0].title = "EQ";
    groups[1].title = "Compressor";
    groups[2].title = "Limiter";
    groups[3].title = "Output";

    addKnob (groups[0], p::eqLowFreq, "Low freq");
    addKnob (groups[0], p::eqLowGain, "Low gain");
    addKnob (groups[0], p::eqBell1Freq, "Bell 1 freq");
    addKnob (groups[0], p::eqBell1Gain, "Bell 1 gain");
    addKnob (groups[0], p::eqBell1Q, "Bell 1 Q");
    addKnob (groups[0], p::eqBell2Freq, "Bell 2 freq");
    addKnob (groups[0], p::eqBell2Gain, "Bell 2 gain");
    addKnob (groups[0], p::eqBell2Q, "Bell 2 Q");
    addKnob (groups[0], p::eqHighFreq, "High freq");
    addKnob (groups[0], p::eqHighGain, "High gain");
    addKnob (groups[1], p::compThreshold, "Thresh");
    addKnob (groups[1], p::compRatio, "Ratio");
    addKnob (groups[1], p::compKnee, "Knee");
    addKnob (groups[1], p::compAttack, "Attack");
    addKnob (groups[1], p::compRelease, "Release");
    addKnob (groups[1], p::compSidechainHpf, "SC HPF");
    addKnob (groups[1], p::compMakeup, "Makeup");
    addKnob (groups[2], p::limDrive, "Drive");
    addKnob (groups[2], p::limCeiling, "Ceiling");
    addKnob (groups[2], p::limRelease, "Release");
    addKnob (groups[3], p::outputGain, "Output");

    const char* bypassIds[] = { p::eqBypass, p::compBypass, p::limBypass };
    for (size_t i = 0; i < 3; ++i)
    {
        addAndMakeVisible (groups[i].bypass);
        buttonAttachments.push_back (std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (apvts, bypassIds[i], groups[i].bypass));
    }
}

AdvancedPage::~AdvancedPage()
{
    sliderAttachments.clear();
    buttonAttachments.clear();
}

void AdvancedPage::addKnob (Group& group, const char* id, const char* name)
{
    auto knob = std::make_unique<Knob> (name);
    addAndMakeVisible (*knob);
    sliderAttachments.push_back (std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (apvts, id, knob->slider()));
    if (auto* param = apvts.getParameter (id); param != nullptr && param->getLabel().isNotEmpty())
        knob->slider().setTextValueSuffix ((param->getLabel().startsWithChar (':') ? "" : " ") + param->getLabel());
    group.knobs.push_back (std::move (knob));
}

void AdvancedPage::update (const UiState&) {}

FooterSpec AdvancedPage::footer (const UiState&)
{
    return {};
}

void AdvancedPage::resized()
{
    auto area = getLocalBounds().reduced (pad, 28);
    area.removeFromTop (60 + 16);
    constexpr int cardHeight = 170;
    constexpr int gap = 14;

    groups[0].bounds = area.removeFromTop (cardHeight);
    area.removeFromTop (gap);
    auto row = area.removeFromTop (cardHeight);
    constexpr int slot = 66;
    groups[1].bounds = row.removeFromLeft (slot * 7 + 36);
    row.removeFromLeft (gap);
    groups[2].bounds = row.removeFromLeft (slot * 3 + 36);
    row.removeFromLeft (gap);
    groups[3].bounds = row;

    for (auto& group : groups)
    {
        auto inner = group.bounds.reduced (18, 14);
        auto header = inner.removeFromTop (22);
        group.bypass.setBounds (header.removeFromRight (84));
        inner.removeFromTop (10);
        const int count = static_cast<int> (group.knobs.size());
        const int width = inner.getWidth() / juce::jmax (1, count);
        for (int k = 0; k < count; ++k)
            group.knobs[static_cast<size_t> (k)]->setBounds (inner.getX() + k * width, inner.getY(), width, juce::jmin (inner.getHeight(), 100));
    }
}

void AdvancedPage::paint (juce::Graphics& g)
{
    auto area = getLocalBounds().reduced (pad, 28);
    auto header = area.removeFromTop (60);
    drawTitle (g, header, "Advanced", "Every parameter, grouped by stage. Changes here are saved with the project.");
    for (auto& group : groups)
    {
        drawCard (g, group.bounds.toFloat(), false, 16.0f);
        g.setColour (colours::bone);
        g.setFont (font (Face::groteskSemiBold, 16.0f));
        g.drawText (group.title, group.bounds.reduced (18, 14).removeFromTop (22), juce::Justification::centredLeft, false);
    }
}
}
