#pragma once

#include <juce_graphics/juce_graphics.h>

// Pictogrammes des boutons, dessinés dans un carré 0..1 (mis à l'échelle au dessin).
namespace Glyphs
{
    inline juce::Path power()
    {
        juce::Path p;
        p.addCentredArc (0.5f, 0.55f, 0.32f, 0.32f, 0.0f, 0.7f, juce::MathConstants<float>::twoPi - 0.7f, true);
        p.startNewSubPath (0.5f, 0.12f);
        p.lineTo (0.5f, 0.5f);
        return p;
    }

    inline juce::Path eye()
    {
        juce::Path p;
        p.startNewSubPath (0.05f, 0.5f);
        p.quadraticTo (0.5f, 0.05f, 0.95f, 0.5f);
        p.quadraticTo (0.5f, 0.95f, 0.05f, 0.5f);
        p.closeSubPath();
        p.addEllipse (0.38f, 0.38f, 0.24f, 0.24f);
        return p;
    }

    // Clé plate (à remplir) : tête ronde avec une mâchoire ouverte, manche à bout arrondi, inclinée à 45°.
    inline juce::Path wrench()
    {
        constexpr float headX = 0.25f, headY = 0.5f, headR = 0.21f;  // tête
        constexpr float jaw = 0.075f, jawDepth = 0.23f;                // demi-ouverture et fond de la mâchoire
        constexpr float handle = 0.075f, handleEnd = 0.93f;           // demi-épaisseur et bout du manche
        const auto edge = std::asin (jaw / headR);

        auto onHead = [&] (float angle) { return juce::Point<float> (headX + headR * std::cos (angle), headY + headR * std::sin (angle)); };

        juce::Path p;
        p.startNewSubPath (onHead (juce::MathConstants<float>::pi + edge));

        // Dessus de la tête, de la mâchoire jusqu'au manche.
        for (int i = 1; i <= 16; ++i)
            p.lineTo (onHead (juce::jmap ((float) i / 16.0f, juce::MathConstants<float>::pi + edge, juce::MathConstants<float>::twoPi - edge)));

        // Manche, bout arrondi.
        p.lineTo (handleEnd - handle, headY - handle);

        for (int i = 1; i < 8; ++i)
        {
            const auto a = -juce::MathConstants<float>::halfPi + juce::MathConstants<float>::pi * (float) i / 8.0f;
            p.lineTo (handleEnd - handle + handle * std::cos (a), headY + handle * std::sin (a));
        }

        p.lineTo (handleEnd - handle, headY + handle);

        // Dessous de la tête, du manche jusqu'à la mâchoire.
        for (int i = 0; i <= 16; ++i)
            p.lineTo (onHead (juce::jmap ((float) i / 16.0f, edge, juce::MathConstants<float>::pi - edge)));

        // Mâchoire ouverte.
        p.lineTo (jawDepth, headY + jaw);
        p.lineTo (jawDepth, headY - jaw);
        p.closeSubPath();

        // Tête en haut à droite, manche en bas à gauche.
        p.applyTransform (juce::AffineTransform::rotation (juce::MathConstants<float>::pi * 0.75f, 0.5f, 0.5f));
        return p;
    }

    inline juce::Path dice()
    {
        juce::Path p;
        p.addRoundedRectangle (0.1f, 0.1f, 0.8f, 0.8f, 0.14f);

        for (auto [x, y] : { std::pair { 0.32f, 0.32f }, { 0.68f, 0.32f }, { 0.5f, 0.5f }, { 0.32f, 0.68f }, { 0.68f, 0.68f } })
            p.addEllipse (x - 0.05f, y - 0.05f, 0.1f, 0.1f);

        return p;
    }

    inline juce::Path padlock()
    {
        juce::Path p;
        p.addRoundedRectangle (0.2f, 0.45f, 0.6f, 0.45f, 0.06f);
        p.startNewSubPath (0.32f, 0.45f);
        p.lineTo (0.32f, 0.3f);
        p.addCentredArc (0.5f, 0.3f, 0.18f, 0.18f, 0.0f, -juce::MathConstants<float>::halfPi, juce::MathConstants<float>::halfPi, false);
        p.lineTo (0.68f, 0.45f);
        return p;
    }
}
