#pragma once

#include <juce_core/juce_core.h>

// Filtre d'état 2 pôles en forme TPT (Zavalishin / Simper) : stable même quand on le module, sorties passe-bas et
// passe-haut simultanées. Partagé par les nouveaux modules (Delay, puis Flanger, Reverb...). Q fixe à 0,707
// (Butterworth) par défaut : pente de 12 dB / octave sans bosse.
struct Svf
{
    struct Coeffs
    {
        float a1 = 1.0f, a2 = 0.0f, a3 = 0.0f, k = juce::MathConstants<float>::sqrt2;
    };

    static Coeffs coeffs (float cutoffHz, double sampleRate, float q = 0.70710678f) noexcept
    {
        const auto fc = juce::jlimit (10.0f, (float) sampleRate * 0.45f, cutoffHz);
        const auto g = std::tan (juce::MathConstants<float>::pi * fc / (float) sampleRate);
        Coeffs c;
        c.k = 1.0f / q;
        c.a1 = 1.0f / (1.0f + g * (g + c.k));
        c.a2 = g * c.a1;
        c.a3 = g * c.a2;
        return c;
    }

    void reset() noexcept { ic1 = ic2 = 0.0f; }

    float lowPass (float x, const Coeffs& c) noexcept
    {
        float high = 0.0f;
        return process (x, c, high);
    }

    float highPass (float x, const Coeffs& c) noexcept
    {
        float high = 0.0f;
        process (x, c, high);
        return high;
    }

    // Renvoie le passe-bas, met le passe-haut dans highOut.
    float process (float x, const Coeffs& c, float& highOut) noexcept
    {
        const auto v3 = x - ic2;
        const auto v1 = c.a1 * ic1 + c.a2 * v3;
        const auto v2 = ic2 + c.a2 * ic1 + c.a3 * v3;
        ic1 = 2.0f * v1 - ic1;
        ic2 = 2.0f * v2 - ic2;
        highOut = x - c.k * v1 - v2;
        return v2;
    }

    float ic1 = 0.0f, ic2 = 0.0f;
};
