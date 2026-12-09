// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "ui/Pages.h"

namespace mw::ui
{
class Header final : public juce::Component
{
public:
    Header();
    void paint (juce::Graphics&) override;
    void resized() override;
    bool isBypassed() const;
    void refreshBypass();

    StepTabs tabs;
    juce::ToggleButton advanced { "Advanced" };
    juce::TextButton about { "About" };
    PowerButton bypass;

private:
    std::unique_ptr<juce::Drawable> logo;
    juce::Rectangle<int> bypassedLabel;
    bool shownBypassed = false;
};

class Footer final : public juce::Component
{
public:
    Footer();
    void setSpec (const FooterSpec& spec);
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    FooterSpec spec;
    juce::TextButton left;
    juce::TextButton right;
};
}
