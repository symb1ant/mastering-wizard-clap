// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include <memory>

namespace mw::ui
{
class AboutOverlay final : public juce::Component
{
public:
    static constexpr const char* freeText = "Free software under the GNU AGPL v3 or later, with no warranty.";
    static constexpr const char* sourceText = "Source: github.com/symb1ant/mastering-wizard-clap";
    static constexpr const char* licencesText = "Third-party licences are in the Licences folder of the download.";
    static constexpr const char* siteText = "symbiant.studio";

    AboutOverlay();

    static juce::String versionText();
    static juce::String copyrightText();

    void open();
    void close();

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseUp (const juce::MouseEvent&) override;
    bool keyPressed (const juce::KeyPress&) override;

private:
    juce::Rectangle<int> cardBounds() const;

    std::unique_ptr<juce::Drawable> logo;
    juce::HyperlinkButton site;
    juce::TextButton closeButton { "Close" };
};
}
