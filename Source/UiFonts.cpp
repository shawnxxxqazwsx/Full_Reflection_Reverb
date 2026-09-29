#include "UiTokens.h"

#include <BinaryData.h>

namespace fr::ui
{
namespace
{
    Theme& themeSlot() noexcept
    {
        static Theme t = Theme::minimal;
        return t;
    }

    juce::Typeface::Ptr loadFace (const void* data, size_t size)
    {
        if (data == nullptr || size == 0)
            return {};
        return juce::Typeface::createSystemTypefaceFor (data, size);
    }
}

Theme sessionTheme() noexcept { return themeSlot(); }

void setSessionTheme (Theme t) noexcept { themeSlot() = t; }

const Palette& palette() noexcept
{
    return sessionTheme() == Theme::blueprint ? kBlueprint : kMinimal;
}

juce::Font font (float height, Weight weight)
{
    // Inter (OFL), three static cuts. Loaded once from BinaryData.
    static const juce::Typeface::Ptr regular = loadFace (FrrUiAssets::InterRegular_ttf,
                                                         (size_t) FrrUiAssets::InterRegular_ttfSize);
    static const juce::Typeface::Ptr medium  = loadFace (FrrUiAssets::InterMedium_ttf,
                                                         (size_t) FrrUiAssets::InterMedium_ttfSize);
    static const juce::Typeface::Ptr semi    = loadFace (FrrUiAssets::InterSemiBold_ttf,
                                                         (size_t) FrrUiAssets::InterSemiBold_ttfSize);

    const juce::Typeface::Ptr face = weight == Weight::semibold ? semi
                                   : weight == Weight::medium   ? medium
                                                                : regular;
    juce::FontOptions opt;
    opt = opt.withHeight (height);
    if (face != nullptr)
        opt = opt.withTypeface (face);
    return juce::Font (opt);
}
}
