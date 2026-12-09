// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace mw::ui
{
namespace colours
{
inline const juce::Colour ink { 0xff0e0f11 };
inline const juce::Colour graphite { 0xff16181c };
inline const juce::Colour slate { 0xff1e2126 };
inline const juce::Colour line { 0xff2a2e35 };
inline const juce::Colour bone { 0xfff2f2f0 };
inline const juce::Colour fog { 0xff9ba1aa };
inline const juce::Colour ember { 0xffff7a1a };
inline const juce::Colour emberHover { 0xffff9a4d };
inline const juce::Colour signal { 0xff4fb3d9 };
}

namespace sizes
{
inline constexpr int width = 960;
inline constexpr int height = 640;
inline constexpr int minWidth = 800;
inline constexpr int maxWidth = 1440;
inline constexpr int headerHeight = 64;
inline constexpr int footerHeight = 64;
inline constexpr int sidePadding = 40;
}

enum class Face
{
    interRegular,
    interMedium,
    interSemiBold,
    groteskSemiBold,
    groteskBold,
    monoRegular,
    monoSemiBold
};

juce::Typeface::Ptr typeface (Face face);
juce::Font font (Face face, float pixelSize, float letterSpacingPx = 0.0f);

inline juce::Font wordmarkFont() { return font (Face::groteskBold, 18.0f, -0.3f); }
inline juce::Font titleFont() { return font (Face::groteskBold, 28.0f, -0.5f); }
inline juce::Font cardTitleFont() { return font (Face::groteskSemiBold, 20.0f); }
inline juce::Font labelFont() { return font (Face::monoRegular, 11.0f, 1.5f); }

std::unique_ptr<juce::Drawable> createLogo();
}
