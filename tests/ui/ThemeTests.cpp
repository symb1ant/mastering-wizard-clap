// SPDX-License-Identifier: AGPL-3.0-or-later
#include "ui/Theme.h"

#include <catch2/catch_test_macros.hpp>

TEST_CASE ("Every embedded font loads with its own name", "[ui]")
{
    juce::ScopedJuceInitialiser_GUI init;
    using mw::ui::Face;
    struct Expected
    {
        Face face;
        const char* family;
        const char* style;
    };
    const Expected expected[] = {
        { Face::interRegular, "MW Inter", "Regular" },
        { Face::interMedium, "MW Inter", "Medium" },
        { Face::interSemiBold, "MW Inter", "SemiBold" },
        { Face::groteskSemiBold, "MW Space Grotesk", "SemiBold" },
        { Face::groteskBold, "MW Space Grotesk", "Bold" },
        { Face::monoRegular, "MW JetBrains Mono", "Regular" },
        { Face::monoSemiBold, "MW JetBrains Mono", "SemiBold" },
    };
    for (const auto& e : expected)
    {
        const auto tf = mw::ui::typeface (e.face);
        REQUIRE (tf != nullptr);
        CHECK (tf->getName() == e.family);
        CHECK (tf->getStyle() == e.style);
    }
}

TEST_CASE ("Bold weights are wider than regular ones", "[ui]")
{
    juce::ScopedJuceInitialiser_GUI init;
    using mw::ui::Face;
    const auto width = [] (Face f) { return juce::GlyphArrangement::getStringWidth (mw::ui::font (f, 40.0f), "Mastering Wizard"); };
    CHECK (width (Face::interSemiBold) > width (Face::interRegular));
    CHECK (width (Face::groteskBold) > width (Face::groteskSemiBold));
    CHECK (width (Face::monoSemiBold) >= width (Face::monoRegular));
}

TEST_CASE ("Logo SVG loads", "[ui]")
{
    juce::ScopedJuceInitialiser_GUI init;
    const auto logo = mw::ui::createLogo();
    REQUIRE (logo != nullptr);
    CHECK (logo->getDrawableBounds().getWidth() > 0.0f);
}
