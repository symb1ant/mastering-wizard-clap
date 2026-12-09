// SPDX-License-Identifier: AGPL-3.0-or-later
#include "ui/Widgets.h"

#include "ui/Format.h"

#include <cmath>

namespace mw::ui
{
namespace
{
float textWidth (const juce::Font& f, const juce::String& text)
{
    return juce::GlyphArrangement::getStringWidth (f, text);
}

void drawText (juce::Graphics& g, const juce::String& text, const juce::Font& f, juce::Colour colour, juce::Rectangle<int> area,
               juce::Justification justification = juce::Justification::centredLeft)
{
    g.setColour (colour);
    g.setFont (f);
    g.drawText (text, area, justification, false);
}
}

void drawCard (juce::Graphics& g, juce::Rectangle<float> bounds, bool selected, float radius)
{
    if (selected)
    {
        g.setColour (colours::slate);
        g.fillRoundedRectangle (bounds, radius);
        g.setColour (colours::ember);
        g.drawRoundedRectangle (bounds.reduced (1.0f), radius - 1.0f, 2.0f);
        return;
    }
    g.setColour (colours::graphite);
    g.fillRoundedRectangle (bounds, radius);
    g.setColour (colours::line);
    g.drawRoundedRectangle (bounds.reduced (0.5f), radius, 1.0f);
}

void drawValueWithUnit (juce::Graphics& g, juce::Rectangle<int> area, const juce::String& value, const juce::String& unit,
                        const juce::Font& valueFont, const juce::Font& unitFont, juce::Colour valueColour, juce::Justification justification,
                        float unitGap)
{
    if (unitGap < 0.0f)
        unitGap = textWidth (valueFont, " ");
    const float valueWidth = textWidth (valueFont, value);
    const float unitWidth = unit.isEmpty() ? 0.0f : textWidth (unitFont, unit);
    const float total = valueWidth + (unit.isEmpty() ? 0.0f : unitGap + unitWidth);

    float x = static_cast<float> (area.getX());
    if (justification.testFlags (juce::Justification::horizontallyCentred))
        x = area.toFloat().getCentreX() - total * 0.5f;
    else if (justification.testFlags (juce::Justification::right))
        x = static_cast<float> (area.getRight()) - total;

    const float baseline = area.toFloat().getCentreY() + (valueFont.getAscent() - valueFont.getDescent()) * 0.5f;
    g.setColour (valueColour);
    g.setFont (valueFont);
    g.drawSingleLineText (value, juce::roundToInt (x), juce::roundToInt (baseline));
    if (unit.isNotEmpty())
    {
        g.setColour (colours::fog);
        g.setFont (unitFont);
        g.drawSingleLineText (unit, juce::roundToInt (x + valueWidth + unitGap), juce::roundToInt (baseline));
    }
}

ReadoutCard::ReadoutCard (juce::String labelText, juce::String unitText, bool accentValue)
    : label (std::move (labelText)), unit (std::move (unitText)), value (dash()), accent (accentValue)
{
}

void ReadoutCard::setValue (const juce::String& newValue)
{
    if (newValue != value)
    {
        value = newValue;
        repaint();
    }
}

void ReadoutCard::paint (juce::Graphics& g)
{
    drawCard (g, getLocalBounds().toFloat(), false, 14.0f);
    auto area = getLocalBounds().reduced (18, 16);
    drawText (g, label, labelFont(), colours::fog, area.removeFromTop (14));
    area.removeFromTop (6);
    drawValueWithUnit (g, area.removeFromTop (44), value, unit, font (Face::monoSemiBold, 32.0f), font (Face::monoRegular, 14.0f),
                       accent ? colours::ember : colours::bone);
}

void MeterBar::setValues (double levelLufs, double targetLufs)
{
    level = levelLufs;
    target = targetLufs;
    repaint();
}

void MeterBar::paint (juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat();
    const auto track = bounds.withSizeKeepingCentre (bounds.getWidth(), 14.0f);
    const auto fraction = [] (double v)
    { return static_cast<float> (juce::jlimit (0.0, 1.0, (v - minimum) / (maximum - minimum))); };

    g.setColour (colours::graphite);
    g.fillRoundedRectangle (track, 7.0f);
    g.setColour (colours::line);
    g.drawRoundedRectangle (track.reduced (0.5f), 7.0f, 1.0f);

    if (std::isfinite (level) && level > minimum)
    {
        g.setColour (colours::ember);
        g.fillRoundedRectangle (track.withWidth (juce::jmax (14.0f, track.getWidth() * fraction (level))), 7.0f);
    }

    const float tickX = track.getX() + track.getWidth() * fraction (target);
    g.setColour (colours::signal);
    g.fillRect (juce::Rectangle<float> (tickX - 1.0f, track.getY() - 5.0f, 2.0f, track.getHeight() + 10.0f));
}

void TonalChart::setValues (const std::optional<dsp::tonal::BandValues>& differencesDb, const std::array<bool, 6>& correctedBands)
{
    differences = differencesDb;
    corrected = correctedBands;
    repaint();
}

void TonalChart::paint (juce::Graphics& g)
{
    static constexpr const char* names[] = { "SUB", "LOW", "L-MID", "MID", "PRES", "AIR" };
    constexpr float pixelsPerDb = 20.0f;
    constexpr float gap = 10.0f;
    constexpr float labelHeight = 14.0f;

    auto area = getLocalBounds().toFloat();
    const auto labels = area.removeFromBottom (labelHeight);
    area.removeFromBottom (8.0f);
    const float zeroY = area.getCentreY();
    const float columnWidth = (area.getWidth() - gap * 5.0f) / 6.0f;

    for (int b = 0; b < 6; ++b)
    {
        const float x = area.getX() + static_cast<float> (b) * (columnWidth + gap);
        if (differences)
        {
            const float diff = static_cast<float> ((*differences)[static_cast<size_t> (b)]);
            const float height = juce::jlimit (4.0f, area.getHeight() * 0.5f, std::abs (diff) * pixelsPerDb);
            const auto bar = diff >= 0.0f ? juce::Rectangle<float> (x, zeroY - height, columnWidth, height)
                                          : juce::Rectangle<float> (x, zeroY + 2.0f, columnWidth, height);
            g.setColour (corrected[static_cast<size_t> (b)] ? colours::ember : colours::fog);
            g.fillRoundedRectangle (bar, juce::jmin (4.0f, height * 0.5f));
        }
        g.setColour (colours::fog);
        g.setFont (font (Face::monoRegular, 10.0f));
        g.drawText (names[b], juce::Rectangle<float> (x - gap * 0.5f, labels.getY(), columnWidth + gap, labelHeight),
                    juce::Justification::centred, false);
    }

    g.setColour (colours::signal);
    g.fillRect (juce::Rectangle<float> (area.getX(), zeroY - 1.0f, area.getWidth(), 2.0f));
}

TargetCard::TargetCard (const wizard::TargetSpec& targetSpec) : spec (targetSpec)
{
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

void TargetCard::setState (bool isSelected, double changeDb)
{
    if (isSelected != selected || std::abs (changeDb - change) > 1.0e-9)
    {
        selected = isSelected;
        change = changeDb;
        repaint();
    }
}

void TargetCard::paint (juce::Graphics& g)
{
    drawCard (g, getLocalBounds().toFloat(), selected, 16.0f);
    if (! selected)
    {
        g.setColour (colours::line);
        g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (1.0f), 15.0f, 2.0f);
    }

    auto area = getLocalBounds().reduced (18, 14);
    auto titleRow = area.removeFromTop (34);

    const auto pillFont = font (Face::monoRegular, 12.0f);
    const auto pillText = std::isfinite (change) ? number (change, 1, true) + " dB" : dash();
    const float pillWidth = textWidth (pillFont, pillText) + 20.0f;
    const auto pill = titleRow.removeFromRight (juce::roundToInt (pillWidth)).withSizeKeepingCentre (juce::roundToInt (pillWidth), 24).toFloat();
    g.setColour (colours::ink);
    g.fillRoundedRectangle (pill, 12.0f);
    drawText (g, pillText, pillFont, selected ? colours::ember : colours::fog, pill.toNearestInt(), juce::Justification::centred);

    drawText (g, spec.name, cardTitleFont(), colours::bone, titleRow);
    area.removeFromTop (8);

    auto values = area.removeFromTop (34);
    const auto valueFont = font (Face::monoSemiBold, 22.0f);
    const auto unitFont = font (Face::monoRegular, 13.0f);
    const auto loudness = number (spec.integratedLufs, 0);
    const float space = textWidth (valueFont, " ");
    drawValueWithUnit (g, values, loudness, "LUFS", valueFont, unitFont, colours::bone);
    const float offset = textWidth (valueFont, loudness) + space + textWidth (unitFont, "LUFS") + space * 2.0f;
    drawValueWithUnit (g, values.withTrimmedLeft (juce::roundToInt (offset)), number (spec.ceilingDbtp, 1), "dBTP", valueFont, unitFont,
                       colours::bone);

    area.removeFromTop (8);
    drawText (g, spec.description, font (Face::interRegular, 13.0f), colours::fog, area.removeFromTop (20));
}

void TargetCard::mouseUp (const juce::MouseEvent& e)
{
    if (getLocalBounds().contains (e.getPosition()) && onClick)
        onClick();
}

SuggestionRow::SuggestionRow()
{
    addAndMakeVisible (tick);
    tick.onClick = [this]
    {
        if (onToggle)
            onToggle (tick.getToggleState());
    };
}

void SuggestionRow::setRow (const wizard::Row& row, bool ticked, bool isUpdating)
{
    title = juce::String::fromUTF8 (row.title.c_str());
    value = fromUtf8 (row.value);
    reason = fromUtf8 (row.reason);
    updating = isUpdating;
    tick.setToggleState (ticked, juce::dontSendNotification);
    tick.setEnabled (! isUpdating);
    repaint();
}

void SuggestionRow::resized()
{
    tick.setBounds (16, (getHeight() - 18) / 2, 18, 18);
}

void SuggestionRow::paint (juce::Graphics& g)
{
    drawCard (g, getLocalBounds().toFloat(), false, 14.0f);
    auto area = getLocalBounds().reduced (16, 10).withTrimmedLeft (18 + 14);
    auto top = area.removeFromTop (24);
    const auto valueFont = font (Face::monoRegular, 14.0f);
    const auto valueWidth = juce::roundToInt (textWidth (valueFont, value)) + 2;
    const bool active = tick.getToggleState() && ! updating;
    drawText (g, value, valueFont, active ? colours::ember : colours::fog, top.removeFromRight (valueWidth), juce::Justification::centredRight);
    drawText (g, title, font (Face::interSemiBold, 15.0f), colours::bone, top.withTrimmedRight (12));
    area.removeFromTop (3);
    drawText (g, reason, font (Face::interRegular, 12.0f), colours::fog, area.removeFromTop (18));
}

void SegmentedAB::setPlayingA (bool a)
{
    if (a != playingA)
    {
        playingA = a;
        repaint();
    }
}

void SegmentedAB::paint (juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat();
    g.setColour (colours::ink);
    g.fillRoundedRectangle (bounds, 12.0f);
    g.setColour (colours::line);
    g.drawRoundedRectangle (bounds.reduced (0.5f), 12.0f, 1.0f);

    auto inner = bounds.reduced (5.0f);
    const auto a = inner.removeFromLeft (inner.getWidth() * 0.5f);
    const auto b = inner;
    const auto f = font (Face::monoSemiBold, 14.0f);
    const auto drawSegment = [&] (juce::Rectangle<float> r, const juce::String& text, bool selected)
    {
        if (selected)
        {
            g.setColour (colours::ember);
            g.fillRoundedRectangle (r, 9.0f);
        }
        drawText (g, text, f, selected ? colours::ink : colours::fog, r.toNearestInt(), juce::Justification::centred);
    };
    drawSegment (a, "A" + dot() + "Before", playingA);
    drawSegment (b, "B" + dot() + "After", ! playingA);
}

void SegmentedAB::mouseUp (const juce::MouseEvent& e)
{
    const bool a = e.getPosition().x < getWidth() / 2;
    if (a != playingA && onChange)
        onChange (a);
}

void StepTabs::setState (int activeStep, const std::array<bool, numSteps>& reachableSteps)
{
    if (activeStep != active || reachableSteps != reachable)
    {
        active = activeStep;
        reachable = reachableSteps;
        repaint();
    }
}

int StepTabs::preferredWidth() const
{
    const auto last = tabBounds (numSteps - 1);
    return last.getRight() + 1;
}

juce::Rectangle<int> StepTabs::tabBounds (int index) const
{
    static constexpr const char* labels[] = { "1 Learn", "2 Target", "3 Review", "4 Done" };
    const auto f = font (Face::interMedium, 13.0f);
    float x = 0.0f;
    for (int i = 0; i < numSteps; ++i)
    {
        const float w = textWidth (f, labels[i]) + 28.0f;
        if (i == index)
            return juce::Rectangle<float> (x, (static_cast<float> (getHeight()) - 30.0f) * 0.5f, w, 30.0f).toNearestInt();
        x += w + 6.0f;
    }
    return {};
}

void StepTabs::paint (juce::Graphics& g)
{
    static constexpr const char* labels[] = { "1 Learn", "2 Target", "3 Review", "4 Done" };
    const auto f = font (Face::interMedium, 13.0f);
    const auto mouse = getMouseXYRelative();
    for (int i = 0; i < numSteps; ++i)
    {
        const auto r = tabBounds (i);
        if (i == active)
        {
            g.setColour (colours::ember);
            g.fillRoundedRectangle (r.toFloat(), static_cast<float> (r.getHeight()) * 0.5f);
            drawText (g, labels[i], f, colours::ink, r, juce::Justification::centred);
            continue;
        }
        auto colour = colours::fog;
        if (! reachable[static_cast<size_t> (i)])
            colour = colour.withAlpha (0.4f);
        else if (isMouseOver() && r.contains (mouse))
            colour = colours::bone;
        drawText (g, labels[i], f, colour, r, juce::Justification::centred);
    }
}

void StepTabs::mouseMove (const juce::MouseEvent&)
{
    repaint();
}

void StepTabs::mouseUp (const juce::MouseEvent& e)
{
    for (int i = 0; i < numSteps; ++i)
        if (tabBounds (i).contains (e.getPosition()) && reachable[static_cast<size_t> (i)] && i != active && onSelect)
            onSelect (i);
}

LearnButton::LearnButton() : juce::Button ("Learn")
{
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

void LearnButton::setState (bool isLearning, const juce::String& newSubtitle)
{
    if (isLearning != learning || newSubtitle != subtitle)
    {
        learning = isLearning;
        subtitle = newSubtitle;
        repaint();
    }
}

void LearnButton::paintButton (juce::Graphics& g, bool highlighted, bool down)
{
    const auto bounds = getLocalBounds().toFloat().reduced (1.0f);
    g.setColour (colours::line);
    g.drawEllipse (bounds, 1.0f);

    const auto ringBounds = bounds.reduced (5.5f);
    g.setColour (colours::graphite);
    g.fillEllipse (ringBounds);
    auto ring = learning ? colours::ember : colours::line;
    if (highlighted && ! learning)
        ring = ring.brighter (0.25f);
    if (down)
        ring = colours::emberHover;
    g.setColour (ring);
    g.drawEllipse (ringBounds, 10.0f);

    auto centre = getLocalBounds().withSizeKeepingCentre (getWidth(), 84);
    drawText (g, learning ? "Stop" : "Learn", font (Face::groteskBold, 40.0f), colours::bone, centre.removeFromTop (54),
              juce::Justification::centred);
    centre.removeFromTop (6);
    drawText (g, subtitle, font (Face::monoRegular, 14.0f), colours::fog, centre, juce::Justification::centred);
}

PowerButton::PowerButton() : juce::Button ("Bypass")
{
    setClickingTogglesState (true);
    setTooltip (offTooltip);
    onStateChange = [this] { setTooltip (getToggleState() ? onTooltip : offTooltip); };
}

void PowerButton::paintButton (juce::Graphics& g, bool highlighted, bool)
{
    const auto bounds = getLocalBounds().toFloat().reduced (0.5f);
    const bool bypassed = getToggleState();
    if (bypassed)
    {
        g.setColour (highlighted ? colours::emberHover : colours::ember);
        g.fillRoundedRectangle (bounds, 10.0f);
    }
    else
    {
        g.setColour (highlighted ? colours::line : colours::slate);
        g.fillRoundedRectangle (bounds, 10.0f);
        g.setColour (colours::line);
        g.drawRoundedRectangle (bounds, 10.0f, 1.0f);
    }

    const auto icon = bounds.withSizeKeepingCentre (16.0f, 16.0f);
    const float s = icon.getWidth() / 24.0f;
    juce::Path p;
    p.startNewSubPath (icon.getX() + 12.0f * s, icon.getY() + 3.0f * s);
    p.lineTo (icon.getX() + 12.0f * s, icon.getY() + 12.0f * s);
    p.addCentredArc (icon.getX() + 12.0f * s, icon.getY() + 12.9f * s, 8.0f * s, 8.0f * s, 0.0f, 0.795f,
                     juce::MathConstants<float>::twoPi - 0.795f, true);
    g.setColour (bypassed ? colours::ink : (highlighted ? colours::bone : colours::fog));
    g.strokePath (p, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

Knob::Knob (juce::String knobName) : name (std::move (knobName))
{
    addAndMakeVisible (dial);
    dial.onValueChange = [this] { repaint(); };
}

void Knob::resized()
{
    dial.setBounds (getLocalBounds().withTrimmedTop (18).withTrimmedBottom (20));
}

void Knob::paint (juce::Graphics& g)
{
    drawText (g, name.toUpperCase(), font (Face::monoRegular, 10.0f, 0.4f), colours::fog, getLocalBounds().removeFromTop (14),
              juce::Justification::centred);
    drawText (g, dial.getTextFromValue (dial.getValue()), font (Face::monoRegular, 12.0f), colours::fog,
              getLocalBounds().removeFromBottom (16), juce::Justification::centred);
}
}
