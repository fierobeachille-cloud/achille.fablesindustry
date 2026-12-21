#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include "BinaryData.h"

// Logo CRYSALYS (`assets/logo/crysalys-logo-ui.png`, nettoyé depuis `crysalys-logo.png` par `tools/logo/make_logo.py` :
// trame fondue, contours nets) et son halo (`crysalys-logo-glow.png`, même cadre). Les deux images ont une marge autour
// du mot, pour que le halo ne soit pas coupé : glyphBounds() donne la place du mot seul dans le cadre.
// Netteté : des réductions par moitié sont préparées une fois (jamais pendant paint) ; draw() prend la plus petite qui
// couvre encore les pixels réels (échelle de la fenêtre et de l'écran comprises), puis la réduit de moins de 2x.
class LogoMark
{
public:
    LogoMark()
    {
        build (logoLevels, BinaryData::crysalyslogoui_png, BinaryData::crysalyslogoui_pngSize);
        build (glowLevels, BinaryData::crysalyslogoglow_png, BinaryData::crysalyslogoglow_pngSize);
    }

    // Cadre de l'image (marge comprise) pour que le mot occupe exactement `glyph`.
    static juce::Rectangle<float> frameForGlyph (juce::Rectangle<float> glyph)
    {
        const auto scale = glyph.getHeight() / glyphHeight;
        return { glyph.getX() - marginX * scale, glyph.getY() - marginY * scale, frameWidth * scale, frameHeight * scale };
    }

    // Largeur du mot pour une hauteur donnée.
    static float glyphWidthFor (float height) noexcept { return height * glyphWidth / glyphHeight; }

    void draw (juce::Graphics& g, juce::Rectangle<float> glyph, float glowAlpha) const
    {
        const auto frame = frameForGlyph (glyph);
        const auto pixels = frame.getWidth() * g.getInternalContext().getPhysicalPixelScaleFactor();

        g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
        g.setColour (juce::Colours::white);  // drawImage hérite de l'opacité de la couleur courante

        if (glowAlpha > 0.0f)
        {
            g.setOpacity (glowAlpha);
            g.drawImage (pick (glowLevels, pixels), frame, juce::RectanglePlacement::stretchToFit);
        }

        g.setOpacity (1.0f);
        g.drawImage (pick (logoLevels, pixels), frame, juce::RectanglePlacement::stretchToFit);
    }

private:
    // Cadre des PNG (1270 x 315) et place du mot dedans (marge de 40 px + la marge du PNG d'origine, 6 px).
    static constexpr float frameWidth = 1270.0f, frameHeight = 315.0f;
    static constexpr float marginX = 46.0f, marginY = 46.0f;
    static constexpr float glyphWidth = 1178.0f, glyphHeight = 224.0f;

    static void build (std::vector<juce::Image>& levels, const void* data, int size)
    {
        // Image logicielle, libérée avec le LogoMark. Pas l'ImageCache : il garde l'image native jusqu'à 5 s après, et une
        // image native encore vivante au déchargement du module bloque l'arrêt de JUCE.
        auto image = juce::SoftwareImageType().convert (juce::ImageFileFormat::loadFrom (data, (size_t) size));

        if (! image.isValid())
            return;

        levels.push_back (image);

        while (image.getWidth() > 120)
        {
            image = image.rescaled (image.getWidth() / 2, image.getHeight() / 2, juce::Graphics::highResamplingQuality);
            levels.push_back (image);
        }
    }

    // La plus petite réduction encore au moins aussi large que les pixels à remplir.
    static const juce::Image& pick (const std::vector<juce::Image>& levels, float pixels)
    {
        static const juce::Image none;

        if (levels.empty())
            return none;

        for (auto it = levels.rbegin(); it != levels.rend(); ++it)
            if ((float) it->getWidth() >= pixels)
                return *it;

        return levels.front();
    }

    std::vector<juce::Image> logoLevels, glowLevels;
};
