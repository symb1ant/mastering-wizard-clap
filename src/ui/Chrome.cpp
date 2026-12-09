// SPDX-License-Identifier: AGPL-3.0-or-later
#include "ui/Chrome.h"

#include "ui/WizardLookAndFeel.h"

namespace mw::ui
{
Header::Header() : logo (createLogo())
{
    addAndMakeVisible (tabs);
    addAndMakeVisible (advanced);
    WizardLookAndFeel::makeSecondary (about);
    addAndMakeVisible (about);
    addAndMakeVisible (bypass);
    bypass.onClick = [this] { resized(); repaint(); };
}

bool Header::isBypassed() const
{
    return bypass.getToggleState();
}

void Header::refreshBypass()
{
    if (bypass.getToggleState() != shownBypassed)
    {
        shownBypassed = bypass.getToggleState();
        resized();
        repaint();
    }
}

void Header::paint (juce::Graphics& g)
{
    g.fillAll (colours::graphite);
    g.setColour (colours::line);
    g.fillRect (0, getHeight() - 1, getWidth(), 1);

    const auto logoBounds = juce::Rectangle<float> (20.0f, (static_cast<float> (getHeight()) - 28.0f) * 0.5f, 28.0f, 28.0f);
    if (logo != nullptr)
        logo->drawWithin (g, logoBounds, juce::RectanglePlacement::centred, 1.0f);

    const auto f = wordmarkFont();
    const float x = logoBounds.getRight() + 10.0f;
    const float baseline = static_cast<float> (getHeight()) * 0.5f + (f.getAscent() - f.getDescent()) * 0.5f;
    g.setFont (f);
    g.setColour (colours::bone);
    g.drawSingleLineText ("Mastering", juce::roundToInt (x), juce::roundToInt (baseline));
    g.setColour (colours::ember);
    g.drawSingleLineText ("Wizard", juce::roundToInt (x + juce::GlyphArrangement::getStringWidth (f, "Mastering")), juce::roundToInt (baseline));

    if (isBypassed())
    {
        g.setColour (colours::ember);
        g.setFont (font (Face::monoSemiBold, 12.0f, 1.5f));
        g.drawText ("BYPASSED", bypassedLabel, juce::Justification::centredRight, false);
    }
}

void Header::resized()
{
    auto area = getLocalBounds().reduced (20, 0);
    bypass.setBounds (area.removeFromRight (36).withSizeKeepingCentre (36, 36));
    area.removeFromRight (8);
    about.setBounds (area.removeFromRight (62).withSizeKeepingCentre (62, 36));
    area.removeFromRight (8);
    advanced.setBounds (area.removeFromRight (96).withSizeKeepingCentre (96, 24));
    area.removeFromRight (14);
    bypassedLabel = area.removeFromRight (84);

    const auto f = wordmarkFont();
    const int leftEnd = 20 + 28 + 10 + juce::roundToInt (juce::GlyphArrangement::getStringWidth (f, "MasteringWizard"));
    const int rightStart = advanced.getX();
    const int tabsWidth = tabs.preferredWidth();
    tabs.setBounds (leftEnd + (rightStart - leftEnd - tabsWidth) / 2, 0, tabsWidth, getHeight());
}

Footer::Footer()
{
    WizardLookAndFeel::makeSecondary (left);
    WizardLookAndFeel::makePrimary (right);
    addChildComponent (left);
    addChildComponent (right);
    left.onClick = [this]
    {
        if (spec.onLeft)
            spec.onLeft();
    };
    right.onClick = [this]
    {
        if (spec.onRight)
            spec.onRight();
    };
}

void Footer::setSpec (const FooterSpec& newSpec)
{
    const bool changed = newSpec.leftButton != spec.leftButton || newSpec.rightButton != spec.rightButton
                         || newSpec.leftStatus != spec.leftStatus || newSpec.rightStatus != spec.rightStatus
                         || newSpec.rightEnabled != spec.rightEnabled;
    spec = newSpec;
    left.setButtonText (spec.leftButton);
    right.setButtonText (spec.rightButton);
    left.setVisible (spec.leftButton.isNotEmpty());
    right.setVisible (spec.rightButton.isNotEmpty());
    right.setEnabled (spec.rightEnabled);
    if (changed)
    {
        resized();
        repaint();
    }
}

void Footer::resized()
{
    auto area = getLocalBounds().reduced (sizes::sidePadding, 0);
    const auto buttonWidth = [] (const juce::TextButton& b, const juce::Font& f)
    { return juce::roundToInt (juce::GlyphArrangement::getStringWidth (f, b.getButtonText())) + 40; };
    left.setBounds (area.removeFromLeft (buttonWidth (left, font (Face::interMedium, 14.0f))).withSizeKeepingCentre (
        buttonWidth (left, font (Face::interMedium, 14.0f)), 40));
    right.setBounds (area.removeFromRight (buttonWidth (right, font (Face::interSemiBold, 14.0f))).withSizeKeepingCentre (
        buttonWidth (right, font (Face::interSemiBold, 14.0f)), 40));
}

void Footer::paint (juce::Graphics& g)
{
    g.fillAll (colours::graphite);
    g.setColour (colours::line);
    g.fillRect (0, 0, getWidth(), 1);

    g.setFont (font (Face::monoRegular, 12.0f));
    g.setColour (colours::fog);
    auto area = getLocalBounds().reduced (sizes::sidePadding, 0);
    if (spec.leftStatus.isNotEmpty())
        g.drawText (spec.leftStatus, area, juce::Justification::centredLeft, false);
    if (spec.rightStatus.isNotEmpty())
        g.drawText (spec.rightStatus, area, juce::Justification::centredRight, false);
}
}
