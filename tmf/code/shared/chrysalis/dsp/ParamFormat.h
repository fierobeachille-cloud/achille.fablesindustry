#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

// Affichage des valeurs de paramètres et plages courantes, partagés par les modules.
namespace ParamFormat
{
    // Nombre avec un nombre fixe de décimales (juce::String (x, 0) écrirait toutes les décimales).
    inline juce::String fixed (float value, int decimals)
    {
        return decimals > 0 ? juce::String (value, decimals) : juce::String (juce::roundToInt (value));
    }

    inline juce::String ms (float value)
    {
        return fixed (value, value < 10.0f ? 1 : 0) + " ms";
    }

    inline juce::String seconds (float value)
    {
        return value < 1.0f ? ms (value * 1000.0f) : fixed (value, value < 10.0f ? 1 : 0) + " s";
    }

    inline juce::String hz (float value)
    {
        if (value >= 1000.0f)
            return fixed (value * 0.001f, value < 10000.0f ? 1 : 0) + " kHz";

        return fixed (value, value < 1.0f ? 2 : (value < 10.0f ? 1 : 0)) + " Hz";
    }

    inline juce::String db (float value)
    {
        if (std::abs (value) < 0.05f)
            return "0 dB";

        return (value > 0.0f ? "+" : "") + juce::String (value, 1) + " dB";
    }

    inline juce::String signedPercent (float value)
    {
        const auto rounded = juce::roundToInt (value);
        return (rounded > 0 ? "+" : "") + juce::String (rounded) + "%";
    }

    inline juce::NormalisableRange<float> skewed (float min, float max, float centre)
    {
        juce::NormalisableRange<float> range (min, max);
        range.setSkewForCentre (centre);
        return range;
    }
}
