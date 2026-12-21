#pragma once

#include <juce_core/juce_core.h>

#include <cstdint>
#include <cstring>

// Petites fonctions de calcul partagées par les modules (thread audio : sans allocation).
namespace DspUtils
{
    // sin (2 pi x) pour x >= 0, erreur < 0,1 % : largement assez pour un LFO, bien plus léger que std::sin.
    inline float fastSin2Pi (float x) noexcept
    {
        x -= (float) (int) (x + 0.5f);  // ramène dans [-0.5, 0.5[
        const auto y = 8.0f * x - 16.0f * x * std::abs (x);
        return y + 0.225f * (y * std::abs (y) - y);
    }

    // Saturation douce (approximation de tanh), utilisée dans les boucles de feedback.
    inline float softClip (float x) noexcept
    {
        x = juce::jlimit (-3.0f, 3.0f, x);
        const auto x2 = x * x;
        return x * (27.0f + x2) / (27.0f + 9.0f * x2);
    }

    // Vrai si aucune valeur n'est NaN ni infinie. Test des bits d'exposant (tous à 1 = non fini) : se vectorise, bien plus
    // léger que std::isfinite (un appel de fonction par échantillon sous MSVC).
    inline bool allFinite (const float* data, int numSamples) noexcept
    {
        std::uint32_t bad = 0;

        for (int i = 0; i < numSamples; ++i)
        {
            std::uint32_t bits;
            std::memcpy (&bits, data + i, sizeof (bits));
            bad |= (std::uint32_t) ((bits & 0x7f800000u) == 0x7f800000u);
        }

        return bad == 0;
    }

    // Avance une phase dans [0, 1[.
    inline void advancePhase (float& phase, float step) noexcept
    {
        phase += step;

        if (phase >= 1.0f)
            phase -= (float) (int) phase;
    }
}
