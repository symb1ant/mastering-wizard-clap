// SPDX-License-Identifier: AGPL-3.0-or-later
#include "ui/AboutOverlay.h"

#include "ui/Theme.h"
#include "ui/Widgets.h"
#include "ui/WizardLookAndFeel.h"

namespace mw::ui
{
namespace
{
constexpr int cardWidth = 460;
constexpr int cardHeight = 296;
constexpr int cardPadding = 28;
}

AboutOverlay::AboutOverlay()
    : logo (createLogo()),
      site (siteText, juce::URL ("https://symbiant.studio"))
{
    site.setFont (font (Face::interMedium, 14.0f), false, juce::Justification::centredLeft);
    site.setColour (juce::HyperlinkButton::textColourId, colours::ember);
    addAndMakeVisible (site);

    WizardLookAndFeel::makeSecondary (closeButton);
    closeButton.onClick = [this] { close(); };
    addAndMakeVisible (closeButton);

    setWantsKeyboardFocus (true);
    setVisible (false);
}

juce::String AboutOverlay::versionText()
{
    return "Version " JucePlugin_VersionString;
}

juce::String AboutOverlay::copyrightText()
{
    return juce::String (juce::CharPointer_UTF8 ("\xc2\xa9 2026 symb1ant"));
}

void AboutOverlay::open()
{
    setVisible (true);
    toFront (false);
    if (isShowing())
        grabKeyboardFocus();
}

void AboutOverlay::close()
{
    setVisible (false);
}

juce::Rectangle<int> AboutOverlay::cardBounds() const
{
    return getLocalBounds().withSizeKeepingCentre (cardWidth, cardHeight);
}

void AboutOverlay::paint (juce::Graphics& g)
{
    g.fillAll (colours::ink.withAlpha (0.8f));
    drawCard (g, cardBounds().toFloat(), false, 16.0f);

    auto area = cardBounds().reduced (cardPadding);
    auto heading = area.removeFromTop (52);
    if (logo != nullptr)
        logo->drawWithin (g, heading.removeFromLeft (48).withSizeKeepingCentre (48, 48).toFloat(), juce::RectanglePlacement::centred, 1.0f);
    heading.removeFromLeft (16);
    g.setColour (colours::bone);
    g.setFont (titleFont());
    g.drawText ("Mastering Wizard", heading.removeFromTop (32), juce::Justification::centredLeft, false);
    g.setColour (colours::fog);
    g.setFont (font (Face::monoRegular, 12.0f));
    g.drawText (versionText(), heading, juce::Justification::centredLeft, false);

    area.removeFromTop (20);
    const auto drawLine = [&] (const juce::String& text, juce::Colour colour)
    {
        g.setColour (colour);
        g.setFont (font (Face::interRegular, 13.0f));
        g.drawText (text, area.removeFromTop (24), juce::Justification::centredLeft, false);
    };
    drawLine (copyrightText(), colours::bone);
    drawLine (freeText, colours::fog);
    drawLine (sourceText, colours::fog);
    drawLine (licencesText, colours::fog);
}

void AboutOverlay::resized()
{
    auto footer = cardBounds().reduced (cardPadding).removeFromBottom (40);
    closeButton.setBounds (footer.removeFromRight (90));
    site.setBounds (footer.withWidth (150).withSizeKeepingCentre (150, 24));
}

void AboutOverlay::mouseUp (const juce::MouseEvent& e)
{
    if (! cardBounds().contains (e.getPosition()))
        close();
}

bool AboutOverlay::keyPressed (const juce::KeyPress& key)
{
    if (key != juce::KeyPress::escapeKey)
        return false;
    close();
    return true;
}
}
