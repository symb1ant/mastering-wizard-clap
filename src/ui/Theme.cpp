// SPDX-License-Identifier: AGPL-3.0-or-later
#include "ui/Theme.h"

#include <MasteringWizardAssets.h>

#include <array>

namespace mw::ui
{
namespace
{
struct Typefaces
{
    std::array<juce::Typeface::Ptr, 7> faces;

    Typefaces()
    {
        using namespace MasteringWizardAssets;
        const auto load = [] (const char* data, int size)
        {
            return juce::Typeface::createSystemTypefaceFor (data, static_cast<size_t> (size));
        };
        faces = { load (InterRegular_ttf, InterRegular_ttfSize),
                  load (InterMedium_ttf, InterMedium_ttfSize),
                  load (InterSemiBold_ttf, InterSemiBold_ttfSize),
                  load (SpaceGroteskSemiBold_ttf, SpaceGroteskSemiBold_ttfSize),
                  load (SpaceGroteskBold_ttf, SpaceGroteskBold_ttfSize),
                  load (JetBrainsMonoRegular_ttf, JetBrainsMonoRegular_ttfSize),
                  load (JetBrainsMonoSemiBold_ttf, JetBrainsMonoSemiBold_ttfSize) };
    }
};

const Typefaces& typefaces()
{
    static const Typefaces instance;
    return instance;
}
}

juce::Typeface::Ptr typeface (Face face)
{
    return typefaces().faces[static_cast<size_t> (face)];
}

juce::Font font (Face face, float pixelSize, float letterSpacingPx)
{
    juce::Font f { juce::FontOptions (typeface (face)).withPointHeight (pixelSize) };
    if (std::abs (letterSpacingPx) > 0.0f)
        f.setExtraKerningFactor (letterSpacingPx / pixelSize);
    return f;
}

std::unique_ptr<juce::Drawable> createLogo()
{
    return juce::Drawable::createFromImageData (MasteringWizardAssets::logosmall_svg, MasteringWizardAssets::logosmall_svgSize);
}
}
