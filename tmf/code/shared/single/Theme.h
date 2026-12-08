#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include "BinaryData.h"

// Charte The Mix (v2) appliquée aux plugins seuls : fond #0D0D0D + grain, violets, lime seulement pour marquer ce qui
// se passe à l'instant, blanc. Big Shoulders Display (titres, capitales) et Figtree (textes, valeurs).
namespace Mix
{
    inline const juce::Colour ground   { 0xff0d0d0d };
    inline const juce::Colour panel    { 0xff161618 };
    inline const juce::Colour raised   { 0xff1f1f23 };
    inline const juce::Colour line     { 0xff2a2a30 };
    inline const juce::Colour violet   { 0xff6b35d4 };
    inline const juce::Colour violet2  { 0xff7b3fe4 };
    inline const juce::Colour violet3  { 0xff3b0f8c };
    inline const juce::Colour lilac    { 0xffb695ff };
    inline const juce::Colour lime     { 0xffc8f135 };
    inline const juce::Colour white    { 0xffffffff };
    inline const juce::Colour ink      { 0xffe8e8e8 };
    inline const juce::Colour muted    { 0xffa3a3a8 };
    inline const juce::Colour off      { 0xff5a5a62 };

    // Palette des bandes de l'EQ et des courbes (violets distincts, jamais de couleur chaude).
    inline juce::Colour bandColour (int index)
    {
        static const juce::Colour colours[] = { juce::Colour (0xff9a68ff), juce::Colour (0xff7b3fe4), juce::Colour (0xffc3a6ff),
                                                juce::Colour (0xff5a2bc0), juce::Colour (0xffe0d2ff), juce::Colour (0xff8e5cf5),
                                                juce::Colour (0xffa982ff), juce::Colour (0xff6d44d8) };
        return colours[(size_t) juce::jlimit (0, 7, index)];
    }

    // Ressources partagées (polices, grain, logo) : aucune variable statique. Elles vivent tant qu'un
    // SharedResourcePointer les tient (la LookAndFeel de chaque fenêtre en garde un), puis sont libérées avant l'arrêt
    // de JUCE. Une image statique dans ImageCache empêchait pluginval de se fermer (même cause que dans PARALLEL).
    struct Resources
    {
        Resources()
        {
            auto load = [] (const char* data, int size) { return juce::Typeface::createSystemTypefaceFor (data, (size_t) size); };
            title = load (BinaryData::BigShouldersDisplayBlack_ttf, BinaryData::BigShouldersDisplayBlack_ttfSize);
            titleBold = load (BinaryData::BigShouldersDisplayBold_ttf, BinaryData::BigShouldersDisplayBold_ttfSize);
            regular = load (BinaryData::FigtreeRegular_ttf, BinaryData::FigtreeRegular_ttfSize);
            semi = load (BinaryData::FigtreeSemiBold_ttf, BinaryData::FigtreeSemiBold_ttfSize);
            extra = load (BinaryData::FigtreeExtraBold_ttf, BinaryData::FigtreeExtraBold_ttfSize);
            logo = juce::ImageFileFormat::loadFrom (BinaryData::themixlogoblanc_png, (size_t) BinaryData::themixlogoblanc_pngSize);

            // Grain de la charte : bruit fixe tiré une fois, posé en léger voile sur tout le plugin.
            grain = juce::Image (juce::Image::ARGB, 256, 256, true);
            juce::Random random (0x5eed);
            juce::Image::BitmapData data (grain, juce::Image::BitmapData::writeOnly);
            for (int y = 0; y < 256; ++y)
                for (int x = 0; x < 256; ++x)
                {
                    const auto v = (juce::uint8) random.nextInt (256);
                    data.setPixelColour (x, y, juce::Colour (v, v, v, (juce::uint8) 14));
                }
        }

        juce::Typeface::Ptr title, titleBold, regular, semi, extra;
        juce::Image grain, logo;
    };

    using ResourcesPtr = juce::SharedResourcePointer<Resources>;

    namespace Fonts
    {
        // Titres : Big Shoulders Black. Étiquettes : Big Shoulders Bold espacé. Valeurs : Figtree.
        inline juce::Font title (float size)  { ResourcesPtr r; return juce::Font (juce::FontOptions (r->title).withHeight (size)); }
        inline juce::Font label (float size)  { ResourcesPtr r; return juce::Font (juce::FontOptions (r->titleBold).withHeight (size).withKerningFactor (0.08f)); }
        inline juce::Font text (float size, int weight = 400)
        {
            ResourcesPtr r;
            return juce::Font (juce::FontOptions (weight >= 700 ? r->extra : weight >= 500 ? r->semi : r->regular).withHeight (size));
        }
    }

    inline void paintGrain (juce::Graphics& g, juce::Rectangle<int> area)
    {
        ResourcesPtr r;
        g.setTiledImageFill (r->grain, 0, 0, 1.0f);
        g.fillRect (area);
    }

    inline void paintLogo (juce::Graphics& g, juce::Rectangle<float> area, float alpha = 1.0f)
    {
        ResourcesPtr r;
        const auto& logo = r->logo;
        if (logo.isNull())
            return;
        g.setOpacity (alpha);
        g.drawImage (logo, area, juce::RectanglePlacement::xRight | juce::RectanglePlacement::yBottom | juce::RectanglePlacement::onlyReduceInSize);
        g.setOpacity (1.0f);
    }
}
