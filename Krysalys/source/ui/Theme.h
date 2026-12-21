#pragma once

#include <juce_graphics/juce_graphics.h>

#include "Fonts.h"

// Palette et polices centrales : changer ici pour tester un thème clair plus tard.
namespace Theme
{
    inline const juce::Colour background  { 0xff07070b };
    inline const juce::Colour panel       { 0xff10101a };
    inline const juce::Colour grid        { 0xff1c1c2a };
    inline const juce::Colour text        { 0xffd8d8e8 };
    inline const juce::Colour textDim     { 0xff8888a2 };  // Q5 : contraste 4,9:1 sur les fonds sombres (avant 3,3)

    // Palette du moodboard (brief v8, §4.1).
    inline const juce::Colour midnight    { 0xff0d1015 };
    inline const juce::Colour slate       { 0xff19232c };
    inline const juce::Colour mint        { 0xff7de1d0 };
    inline const juce::Colour iris        { 0xffc5a4ff };
    inline const juce::Colour petal       { 0xfff2a7cb };
    inline const juce::Colour gold        { 0xffe8c98a };

    inline const juce::Colour cyan        { 0xff35e8ff };
    inline const juce::Colour violet      { 0xff9b5cff };
    inline const juce::Colour pink        { 0xffff4fc3 };
    inline const juce::Colour green       { 0xff5dffa8 };
    inline const juce::Colour orange      { 0xffff9a3c };
    inline const juce::Colour red         { 0xffff3b4f };

    // Toutes les polices passent par Fonts.h (polices embarquées, 3 rôles). Gras = titre, sinon étiquette.
    // Titres et valeurs : 12 px minimum ; étiquettes : 9 px (Martian Mono, large, reste lisible, brief v10).
    inline juce::FontOptions font (float size, bool bold = false)
    {
        return bold ? Fonts::get (Fonts::Role::title, juce::jmax (12.0f, size))
                    : Fonts::get (Fonts::Role::label, juce::jmax (9.0f, size));
    }

    inline juce::FontOptions mono (float size)
    {
        return Fonts::get (Fonts::Role::value, juce::jmax (12.0f, size));
    }

    inline juce::FontOptions value (float size)
    {
        return Fonts::get (Fonts::Role::value, size);
    }

    // Texte avec effet « écran digital » (toujours actif, brief v9 §13) : décalage 1 px cyan / rose, lueur douce,
    // texte net par-dessus, fines scanlines.
    inline void drawDigitalText (juce::Graphics& g, const juce::String& content, juce::Rectangle<float> area,
                                 juce::Justification justification, juce::Colour colour)
    {
        g.setColour (juce::Colour (0xff35e8ff).withAlpha (0.45f));
        g.drawText (content, area.translated (-1.0f, 0.0f), justification, false);
        g.setColour (juce::Colour (0xffff4fc3).withAlpha (0.45f));
        g.drawText (content, area.translated (1.0f, 0.0f), justification, false);
        g.setColour (colour.withAlpha (0.18f));
        g.drawText (content, area.translated (0.0f, 1.0f), justification, false);

        g.setColour (colour);
        g.drawText (content, area, justification, false);

        juce::RectangleList<float> scanlines;

        for (auto y = area.getY() + 1.0f; y < area.getBottom(); y += 3.0f)
            scanlines.addWithoutMerging ({ area.getX(), y, area.getWidth(), 1.0f });

        g.setColour (juce::Colour (0xff07070b).withAlpha (0.22f));
        g.fillRectList (scanlines);
    }
}
