// SPDX-License-Identifier: AGPL-3.0-or-later
#include "ui/WizardLookAndFeel.h"

#include "ui/Theme.h"

namespace mw::ui
{
namespace
{
bool isPrimary (const juce::Component& c)
{
    return c.getProperties()[WizardLookAndFeel::variantProperty].toString() == WizardLookAndFeel::primary;
}
}

WizardLookAndFeel::WizardLookAndFeel()
{
    setColour (juce::ResizableWindow::backgroundColourId, colours::ink);
    setColour (juce::Label::textColourId, colours::bone);
    setColour (juce::TextButton::textColourOffId, colours::bone);
    setColour (juce::TextButton::textColourOnId, colours::bone);
    setColour (juce::ToggleButton::textColourId, colours::fog);
    setColour (juce::Slider::textBoxTextColourId, colours::fog);
    setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
    setColour (juce::ScrollBar::thumbColourId, colours::line);
}

void WizardLookAndFeel::makePrimary (juce::Button& button)
{
    button.getProperties().set (variantProperty, primary);
}

void WizardLookAndFeel::makeSecondary (juce::Button& button)
{
    button.getProperties().set (variantProperty, secondary);
}

juce::Typeface::Ptr WizardLookAndFeel::getTypefaceForFont (const juce::Font& f)
{
    if (f.getTypefaceName() == juce::Font::getDefaultSansSerifFontName())
        return typeface (Face::interRegular);
    return LookAndFeel_V4::getTypefaceForFont (f);
}

void WizardLookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& button, const juce::Colour&, bool highlighted, bool down)
{
    auto bounds = button.getLocalBounds().toFloat().reduced (0.5f);
    constexpr float radius = 10.0f;

    if (isPrimary (button))
    {
        auto fill = highlighted || down ? colours::emberHover : colours::ember;
        if (! button.isEnabled())
            fill = fill.withAlpha (0.35f);
        g.setColour (fill);
        g.fillRoundedRectangle (bounds, radius);
        return;
    }

    g.setColour (highlighted || down ? colours::line : colours::slate);
    g.fillRoundedRectangle (bounds, radius);
    g.setColour (colours::line);
    g.drawRoundedRectangle (bounds, radius, 1.0f);
}

juce::Font WizardLookAndFeel::getTextButtonFont (juce::TextButton& button, int)
{
    return isPrimary (button) ? font (Face::interSemiBold, 14.0f) : font (Face::interMedium, 14.0f);
}

void WizardLookAndFeel::drawButtonText (juce::Graphics& g, juce::TextButton& button, bool, bool)
{
    auto colour = isPrimary (button) ? colours::ink : colours::bone;
    if (! button.isEnabled())
        colour = colour.withAlpha (isPrimary (button) ? 0.6f : 0.4f);
    g.setColour (colour);
    g.setFont (getTextButtonFont (button, button.getHeight()));
    g.drawFittedText (button.getButtonText(), button.getLocalBounds(), juce::Justification::centred, 1);
}

void WizardLookAndFeel::drawTickBox (juce::Graphics& g, juce::Component& c, float x, float y, float w, float h, bool ticked, bool enabled,
                                     bool highlighted, bool)
{
    const juce::Rectangle<float> box (x, y, w, h);
    const float radius = 3.0f;
    if (ticked)
    {
        g.setColour (enabled ? (highlighted ? colours::emberHover : colours::ember) : colours::fog);
        g.fillRoundedRectangle (box, radius);
        juce::Path tick;
        tick.startNewSubPath (box.getX() + w * 0.24f, box.getY() + h * 0.52f);
        tick.lineTo (box.getX() + w * 0.42f, box.getY() + h * 0.70f);
        tick.lineTo (box.getX() + w * 0.76f, box.getY() + h * 0.30f);
        g.setColour (colours::ink);
        g.strokePath (tick, juce::PathStrokeType (juce::jmax (1.6f, w * 0.13f), juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
    else
    {
        g.setColour (enabled ? colours::bone : colours::fog);
        g.fillRoundedRectangle (box, radius);
    }
    juce::ignoreUnused (c);
}

void WizardLookAndFeel::drawToggleButton (juce::Graphics& g, juce::ToggleButton& button, bool highlighted, bool down)
{
    const float boxSize = 16.0f;
    const float boxY = (static_cast<float> (button.getHeight()) - boxSize) * 0.5f;
    drawTickBox (g, button, 0.0f, boxY, boxSize, boxSize, button.getToggleState(), button.isEnabled(), highlighted, down);

    g.setColour (colours::fog);
    g.setFont (font (Face::interRegular, 13.0f));
    g.drawText (button.getButtonText(), button.getLocalBounds().withTrimmedLeft (static_cast<int> (boxSize) + 8), juce::Justification::centredLeft);
}

void WizardLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height, float position, float startAngle,
                                          float endAngle, juce::Slider& slider)
{
    const auto bounds = juce::Rectangle<int> (x, y, width, height).toFloat();
    const float diameter = juce::jmin (bounds.getWidth(), bounds.getHeight()) - 4.0f;
    const float stroke = juce::jmax (3.0f, diameter * 0.09f);
    const float radius = (diameter - stroke) * 0.5f;
    const auto centre = bounds.getCentre();
    const float angle = startAngle + position * (endAngle - startAngle);

    g.setColour (colours::slate);
    g.fillEllipse (juce::Rectangle<float> (diameter - stroke * 2.4f, diameter - stroke * 2.4f).withCentre (centre));

    juce::Path track;
    track.addCentredArc (centre.x, centre.y, radius, radius, 0.0f, startAngle, endAngle, true);
    g.setColour (colours::line);
    g.strokePath (track, juce::PathStrokeType (stroke, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    if (position > 0.001f)
    {
        juce::Path value;
        value.addCentredArc (centre.x, centre.y, radius, radius, 0.0f, startAngle, angle, true);
        g.setColour (slider.isEnabled() ? colours::ember : colours::fog);
        g.strokePath (value, juce::PathStrokeType (stroke, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
}

juce::Label* WizardLookAndFeel::createSliderTextBox (juce::Slider& slider)
{
    auto* label = LookAndFeel_V4::createSliderTextBox (slider);
    label->setFont (font (Face::monoRegular, 12.0f));
    label->setColour (juce::Label::textColourId, colours::fog);
    label->setColour (juce::Label::backgroundColourId, juce::Colours::transparentBlack);
    label->setColour (juce::Label::outlineColourId, juce::Colours::transparentBlack);
    return label;
}
}
