#pragma once

#include <juce_graphics/juce_graphics.h>

#include "../Fonts.h"

// Langage visuel « Fables » (brief v10) : palette moodboard, franges d'aberration chromatique, grille de points.
// Règles :
//   - la couleur d'un effet n'apparaît que dans ce qui émet de la lumière (pétales, nœud du mode, viseur) ;
//   - une lumière allumée porte une frange rouge à gauche et bleue à droite, dont l'écart suit le niveau audio ;
//   - éteint = plus de couleur ni de frange, la forme reste.
namespace Fables
{
    // Matières et texte.
    inline const juce::Colour ground      { 0xff08090c };
    inline const juce::Colour panel       { 0xff121419 };
    inline const juce::Colour panelRaised { 0xff1a1d23 };
    inline const juce::Colour well        { 0xff050608 };
    inline const juce::Colour ink         { 0xffe6e8ef };
    inline const juce::Colour inkMuted    { 0xff8f95a3 };
    inline const juce::Colour inkOff      { 0xff5d6372 };
    inline const juce::Colour ledOff      { 0xff1f2229 };

    // Couleur de chaque effet (palette du moodboard).
    inline const juce::Colour chorus     { 0xff7de1d0 };  // Bloom Mint
    inline const juce::Colour distortion { 0xffff9a5a };  // braise
    inline const juce::Colour eq         { 0xffe8c98a };  // Warm Gold
    inline const juce::Colour phaser     { 0xffc5a4ff };  // Iris
    inline const juce::Colour halftime   { 0xfff2a7cb };  // Petal
    inline const juce::Colour delay      { 0xff8fb6ff };  // ciel (catalogue Space)
    inline const juce::Colour reverb     { 0xffa6e3ff };  // glacier (catalogue Space)
    inline const juce::Colour stereo     { 0xffa3a8ff };  // pervenche (catalogue Space)
    inline const juce::Colour pumper     { 0xffb5ec7c };  // pousse verte (catalogue Modulation)
    inline const juce::Colour flanger    { 0xff7fd8ff };  // jet d'eau (catalogue Modulation)
    inline const juce::Colour modulation { 0xffeeaaff };  // orchidée (catalogue Modulation)
    inline const juce::Colour doubler    { 0xff9ff0c0 };  // menthe claire (catalogue Modulation)
    inline const juce::Colour bitcrusher { 0xffffd36e };  // ambre (catalogue Color)
    inline const juce::Colour lofi       { 0xffd9b38c };  // papier jauni (catalogue Color)
    inline const juce::Colour reverse    { 0xffff8a8a };  // corail (catalogue Creative)
    inline const juce::Colour pitch      { 0xffe6f27a };  // citron vert (catalogue Creative)
    inline const juce::Colour granular   { 0xffc9a6ff };  // lilas (catalogue Creative)
    inline const juce::Colour scatter    { 0xffff5fa2 };  // rose électrique (v14, Creative)
    inline const juce::Colour mutation   { 0xff4f7dff };  // bleu morpho (v14, Creative)
    inline const juce::Colour flip       { 0xffffb04a };  // catégorie FLIP (v15) : la touche orange de la palette
    inline const juce::Colour bypass     { 0xffff5a4f };  // bypass global engagé, rien d'autre
    inline const juce::Colour neutral    { 0xffdfe3ea };  // knobs globaux (Dry / Wet, Output) : à aucun effet (v11 §1)

    // Franges de l'aberration chromatique.
    inline const juce::Colour fringeRed  { 0xffff3355 };
    inline const juce::Colour fringeBlue { 0xff3b6bff };

    // Écart des franges en pixels : 0,5 px au repos, jusqu'à 2,3 px sur une attaque.
    inline float fringeOffset (float level) noexcept { return 0.5f + 1.8f * juce::jlimit (0.0f, 1.0f, level); }

    // Remplit un chemin avec ses franges rouge / bleue, puis la lumière.
    inline void fillWithFringe (juce::Graphics& g, const juce::Path& path, juce::Colour colour, float level, float fringeAlpha = 0.55f)
    {
        const auto offset = fringeOffset (level);
        g.setColour (fringeRed.withAlpha (fringeAlpha));
        g.fillPath (path, juce::AffineTransform::translation (-offset, 0.0f));
        g.setColour (fringeBlue.withAlpha (fringeAlpha));
        g.fillPath (path, juce::AffineTransform::translation (offset, 0.0f));
        g.setColour (colour);
        g.fillPath (path);
    }

    // Trace un chemin avec ses franges rouge / bleue, puis la lumière.
    inline void strokeWithFringe (juce::Graphics& g, const juce::Path& path, juce::Colour colour, const juce::PathStrokeType& stroke,
                                  float level, float fringeAlpha = 0.6f)
    {
        const auto offset = fringeOffset (level);
        g.setColour (fringeRed.withAlpha (fringeAlpha));
        g.strokePath (path, stroke, juce::AffineTransform::translation (-offset, 0.0f));
        g.setColour (fringeBlue.withAlpha (fringeAlpha));
        g.strokePath (path, stroke, juce::AffineTransform::translation (offset, 0.0f));
        g.setColour (colour);
        g.strokePath (path, stroke);
    }

    // Texte avec franges (nom du preset, mode choisi). Remplace drawDigitalText (scanlines retirées).
    inline void drawFringeText (juce::Graphics& g, const juce::String& text, juce::Rectangle<float> area,
                                juce::Justification justification, juce::Colour colour, float level = 0.0f)
    {
        const auto offset = juce::jmin (1.2f, fringeOffset (level) * 0.6f);
        g.setColour (fringeRed.withAlpha (0.6f));
        g.drawText (text, area.translated (-offset, 0.0f), justification, false);
        g.setColour (fringeBlue.withAlpha (0.65f));
        g.drawText (text, area.translated (offset, 0.0f), justification, false);
        g.setColour (colour);
        g.drawText (text, area, justification, false);
    }

    // Disque (ou rectangle) de points, en un seul Path : à construire une fois par taille, jamais à chaque frame.
    inline juce::Path dotGrid (juce::Rectangle<float> area, float spacing, float dotSize, bool clipToCircle)
    {
        juce::Path dots;
        const auto centre = area.getCentre();
        const auto radius = juce::jmin (area.getWidth(), area.getHeight()) * 0.5f;

        for (auto y = area.getY() + spacing * 0.5f; y < area.getBottom(); y += spacing)
            for (auto x = area.getX() + spacing * 0.5f; x < area.getRight(); x += spacing)
                if (! clipToCircle || centre.getDistanceFrom ({ x, y }) <= radius - dotSize)
                    dots.addEllipse (x - dotSize * 0.5f, y - dotSize * 0.5f, dotSize, dotSize);

        return dots;
    }

    // Halo doux (remplace un flou) : disque en dégradé radial, transparent au bord.
    inline void softGlow (juce::Graphics& g, juce::Point<float> centre, float radiusX, float radiusY, juce::Colour colour, float alpha)
    {
        if (alpha <= 0.002f)
            return;

        juce::ColourGradient glow (colour.withAlpha (alpha), centre, colour.withAlpha (0.0f), centre.translated (radiusX, 0.0f), true);
        glow.addColour (0.45, colour.withAlpha (alpha * 0.55f));
        g.setGradientFill (glow);
        g.fillEllipse (juce::Rectangle<float> (radiusX * 2.0f, radiusY * 2.0f).withCentre (centre));
    }

    // Grain : tuile de bruit gris générée une fois, posée en overlay à 8-16 %. Appeler grainTile() une fois dans le
    // constructeur de l'éditeur pour qu'elle ne soit jamais créée pendant un paint() (piège Direct2D).
    inline const juce::Image& grainTile()
    {
        static const juce::Image tile = []
        {
            juce::Image image (juce::Image::ARGB, 128, 128, true, juce::SoftwareImageType());
            juce::Random random (0x5eed);

            for (int y = 0; y < image.getHeight(); ++y)
                for (int x = 0; x < image.getWidth(); ++x)
                {
                    const auto v = (juce::uint8) random.nextInt (256);
                    image.setPixelAt (x, y, juce::Colour (v, v, v, (juce::uint8) 255));
                }

            return image;
        }();

        return tile;
    }

    inline void fillGrain (juce::Graphics& g, const juce::Path& clip, float amount)
    {
        juce::Graphics::ScopedSaveState state (g);
        g.reduceClipRegion (clip);
        g.setTiledImageFill (grainTile(), 0, 0, amount);
        g.fillPath (clip);
    }

    // Fond de l'interface : grille de points très discrète (4 % de blanc, pas de 7 px).
    // À mettre en cache par l'éditeur (setBufferedToImage sur un composant de fond), pas à redessiner à chaque frame.
    inline void paintGround (juce::Graphics& g, juce::Rectangle<float> area)
    {
        g.setColour (ground);
        g.fillRect (area);
        g.setColour (juce::Colours::white.withAlpha (0.045f));
        g.fillPath (dotGrid (area, 7.0f, 1.6f, false));
    }

    // Typo Instrument (voir Fonts.h, combinaison 3) : titres Archivo Expanded, étiquettes Martian Mono.
    inline juce::FontOptions title (float size) { return Fonts::get (Fonts::Role::title, size); }
    inline juce::FontOptions label (float size) { return Fonts::get (Fonts::Role::label, size); }
    inline juce::FontOptions value (float size) { return Fonts::get (Fonts::Role::value, size); }
}
