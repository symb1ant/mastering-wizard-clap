// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "ui/UiState.h"
#include "ui/Widgets.h"

#include <functional>
#include <memory>
#include <vector>

namespace mw::ui
{
struct FooterSpec
{
    juce::String leftButton;
    juce::String leftStatus;
    juce::String rightButton;
    bool rightEnabled = true;
    juce::String rightStatus;
    std::function<void()> onLeft;
    std::function<void()> onRight;
};

struct WizardActions
{
    std::function<void (int)> goToStep;
    std::function<void()> toggleLearn;
    std::function<void (wizard::Target)> selectTarget;
    std::function<void (const wizard::Ticks&)> changeTicks;
    std::function<void()> apply;
    std::function<void (bool)> playA;
    std::function<void()> startAgain;
};

class Page : public juce::Component
{
public:
    virtual void update (const UiState& state) = 0;
    virtual FooterSpec footer (const UiState& state) = 0;
};

class LearnPage final : public Page
{
public:
    explicit LearnPage (WizardActions& actions);
    void update (const UiState& state) override;
    FooterSpec footer (const UiState& state) override;
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    WizardActions& actions;
    LearnButton learnButton;
    juce::String hint;
    juce::String momentaryText;
    double targetLufs = -14.0;
    ReadoutCard integrated { "INTEGRATED", "LUFS", true };
    ReadoutCard shortTermMax { "SHORT-TERM MAX", "LUFS", false };
    ReadoutCard truePeak { "TRUE PEAK", "dBTP", false };
    ReadoutCard range { "LOUDNESS RANGE", "LU", false };
    MeterBar meter;
};

class TargetPage final : public Page
{
public:
    explicit TargetPage (WizardActions& actions);
    void update (const UiState& state) override;
    FooterSpec footer (const UiState& state) override;
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    WizardActions& actions;
    std::vector<std::unique_ptr<TargetCard>> cards;
    juce::String yourMix;
};

class ReviewPage final : public Page
{
public:
    explicit ReviewPage (WizardActions& actions);
    void update (const UiState& state) override;
    FooterSpec footer (const UiState& state) override;
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    WizardActions& actions;
    TonalChart chart;
    std::vector<std::unique_ptr<SuggestionRow>> rows;
    juce::String subtitle;
    juce::String message;
    wizard::Ticks ticks = wizard::allTicked;
};

class DonePage final : public Page
{
public:
    explicit DonePage (WizardActions& actions);
    void update (const UiState& state) override;
    FooterSpec footer (const UiState& state) override;
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    WizardActions& actions;
    SegmentedAB ab;
    juce::String title, subtitle, abText, playing;
    juce::String beforeValue, beforeDetails, afterValue, afterDetails;
};

class AdvancedPage final : public Page
{
public:
    explicit AdvancedPage (juce::AudioProcessorValueTreeState& state);
    ~AdvancedPage() override;
    void update (const UiState& state) override;
    FooterSpec footer (const UiState& state) override;
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    struct Group
    {
        juce::String title;
        juce::ToggleButton bypass { "Bypass" };
        std::vector<std::unique_ptr<Knob>> knobs;
        juce::Rectangle<int> bounds;
    };

    void addKnob (Group& group, const char* id, const char* name);

    juce::AudioProcessorValueTreeState& apvts;
    std::array<Group, 4> groups;
    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>> sliderAttachments;
    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>> buttonAttachments;
};
}
