// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <juce_core/juce_core.h>

#include <cmath>

namespace mw::ui
{
inline juce::String minusSign()
{
    return juce::String (juce::CharPointer_UTF8 ("\xe2\x88\x92"));
}

inline juce::String dash()
{
    return juce::String (juce::CharPointer_UTF8 ("\xe2\x80\x94"));
}

inline juce::String dot()
{
    return juce::String (juce::CharPointer_UTF8 (" \xc2\xb7 "));
}

inline juce::String number (double value, int decimals, bool showPlus = false)
{
    if (! std::isfinite (value))
        return dash();
    const auto scale = std::pow (10.0, decimals);
    double rounded = std::round (value * scale) / scale;
    if (std::fpclassify (rounded) == FP_ZERO)
        rounded = 0.0;
    const auto magnitude = juce::String (std::abs (rounded), decimals);
    if (rounded < 0.0)
        return minusSign() + magnitude;
    return (showPlus && rounded > 0.0 ? "+" : "") + magnitude;
}

inline juce::String fromUtf8 (const std::string& text)
{
    return juce::String::fromUTF8 (text.c_str()).replace ("-", minusSign());
}

inline juce::String duration (double seconds)
{
    if (! std::isfinite (seconds) || seconds < 0.0)
        seconds = 0.0;
    const auto total = static_cast<int> (seconds);
    return juce::String (total / 60) + ":" + juce::String (total % 60).paddedLeft ('0', 2);
}
}
