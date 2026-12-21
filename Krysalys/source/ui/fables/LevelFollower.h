#pragma once

#include <juce_audio_basics/juce_audio_basics.h>

// Transforme la crête de sortie d'un effet (lue sur EffectModule::takeOutputPeak) en un niveau 0..1 pour les lumières.
// Montée presque immédiate (les attaques se voient), retombée douce (180 ms). Thread GUI, appelé à chaque frame.
// -42 dBFS et moins = 0 ; -6 dBFS et plus = 1.
struct LevelFollower
{
    float level = 0.0f;

    float push (float peak, float seconds) noexcept
    {
        const auto db = juce::Decibels::gainToDecibels (peak, -100.0f);
        const auto target = juce::jlimit (0.0f, 1.0f, (db + 42.0f) / 36.0f);

        if (target > level)
            level += (target - level) * 0.6f;
        else
            level = target + (level - target) * std::exp (-seconds / 0.18f);

        return level;
    }

    void reset() noexcept { level = 0.0f; }
};
