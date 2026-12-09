// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "ui/Theme.h"
#include "wizard/Suggestions.h"

#include <array>
#include <functional>

namespace mw::ui
{
void drawCard (juce::Graphics& g, juce::Rectangle<float> bounds, bool selected, float radius = 14.0f);
void drawValueWithUnit (juce::Graphics& g, juce::Rectangle<int> area, const juce::String& value, const juce::String& unit,
                        const juce::Font& valueFont, const juce::Font& unitFont, juce::Colour valueColour,
                        juce::Justification justification = juce::Justification::centredLeft, float unitGap = -1.0f);

class ReadoutCard final : public juce::Component
{
public:
    ReadoutCard (juce::String label, juce::String unit, bool accent);
    void setValue (const juce::String& value);
    void paint (juce::Graphics&) override;

private:
    juce::String label, unit, value;
    bool accent;
};

class MeterBar final : public juce::Component
{
public:
    static constexpr double minimum = -36.0;
    static constexpr double maximum = 0.0;

    void setValues (double levelLufs, double targetLufs);
    void paint (juce::Graphics&) override;

private:
    double level = minimum;
    double target = -14.0;
};

class TonalChart final : public juce::Component
{
public:
    void setValues (const std::optional<dsp::tonal::BandValues>& differencesDb, const std::array<bool, 6>& corrected);
    void paint (juce::Graphics&) override;

private:
    std::optional<dsp::tonal::BandValues> differences;
    std::array<bool, 6> corrected {};
};

class TargetCard final : public juce::Component
{
public:
    explicit TargetCard (const wizard::TargetSpec& spec);
    void setState (bool selected, double changeDb);
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent&) override;

    std::function<void()> onClick;

private:
    const wizard::TargetSpec& spec;
    bool selected = false;
    double change = 0.0;
};

class SuggestionRow final : public juce::Component
{
public:
    SuggestionRow();
    void setRow (const wizard::Row& row, bool ticked, bool updating);
    void paint (juce::Graphics&) override;
    void resized() override;

    std::function<void (bool)> onToggle;

private:
    juce::ToggleButton tick;
    juce::String title, value, reason;
    bool updating = false;
};

class SegmentedAB final : public juce::Component
{
public:
    void setPlayingA (bool a);
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent&) override;

    std::function<void (bool)> onChange;

private:
    bool playingA = false;
};

class StepTabs final : public juce::Component
{
public:
    static constexpr int numSteps = 4;

    void setState (int active, const std::array<bool, numSteps>& reachable);
    int preferredWidth() const;
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;

    std::function<void (int)> onSelect;

private:
    juce::Rectangle<int> tabBounds (int index) const;
    int active = 0;
    std::array<bool, numSteps> reachable { true, false, false, false };
};

class LearnButton final : public juce::Button
{
public:
    LearnButton();
    void setState (bool learning, const juce::String& subtitle);
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;

private:
    bool learning = false;
    juce::String subtitle;
};

class PowerButton final : public juce::Button
{
public:
    static constexpr const char* offTooltip = "Bypass: hear your mix without the wizard's EQ, compressor and limiter";
    static constexpr const char* onTooltip = "Bypassed: click to switch the wizard's processing back on";

    PowerButton();
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;
};

class Knob final : public juce::Component
{
public:
    explicit Knob (juce::String name);
    juce::Slider& slider() noexcept { return dial; }
    void resized() override;
    void paint (juce::Graphics&) override;

private:
    juce::String name;
    juce::Slider dial { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox };
};
}
