#pragma once

#include "Dynamics.h"

// Étage 2, OPTO : nivellement doux. Détecteur de niveau moyen (RMS court, ~8 ms) sur la voie liée, courbe souple
// (rapport 3:1 à 4:1, genou large), attaque 5 à 16 ms, release en deux phases : une part de la réduction revient vite
// (~60 ms), l'autre lentement (0,8 à 2 s, d'autant plus lent que la compression a été profonde). Le PARTAGE entre les
// deux phases dépend lui aussi de la profondeur (50 / 50 au repos, 42 / 58 à 10 dB) : la voix respire quand l'étage
// travaille peu, et le nivellement devient progressif quand il travaille fort.
// Saturation très douce, à gain unité, dosée par la réduction (nulle quand la saturation est à 0).
class OptoStage
{
public:
    struct Settings
    {
        float thresholdDb = 0.0f, ratio = 3.0f, kneeDb = 12.0f, attackMs = 20.0f;
        float fastReleaseMs = 60.0f, slowReleaseMinMs = 800.0f, slowReleaseMaxMs = 2000.0f;
        float saturation = 0.0f;  // 0..1 : intensité maximale de la coloration
    };

    void prepare (double newSampleRate) noexcept
    {
        sampleRate = newSampleRate;
        rmsCoefficient = Dynamics::coefficient (8.0f, sampleRate);
        setSettings (settings);
        reset();
    }

    void setSettings (const Settings& s) noexcept
    {
        settings = s;
        curve.set (s.thresholdDb, s.ratio, s.kneeDb);
        attack = Dynamics::coefficient (s.attackMs, sampleRate);
        fastRelease = Dynamics::coefficient (s.fastReleaseMs, sampleRate);
        slowReleaseMin = Dynamics::coefficient (s.slowReleaseMinMs, sampleRate);
        slowReleaseMax = Dynamics::coefficient (s.slowReleaseMaxMs, sampleRate);
    }

    void reset() noexcept { meanSquare = fast = slow = 0.0f; }

    // Réduction de gain (dB) pour le carré moyen lié de cet échantillon ((L² + R²) / 2).
    float process (float linkedSquare) noexcept
    {
        meanSquare = rmsCoefficient * meanSquare + (1.0f - rmsCoefficient) * linkedSquare;
        const auto target = curve.reduction (Dynamics::powerToDb (meanSquare));

        fast = target > fast ? attack * fast + (1.0f - attack) * target : fastRelease * fast + (1.0f - fastRelease) * target;

        // Phase lente : plus la réduction tenue est grande (jusqu'à 10 dB), plus le retour est lent.
        const auto depth = juce::jlimit (0.0f, 1.0f, slow / 10.0f);
        const auto slowRelease = slowReleaseMin + depth * (slowReleaseMax - slowReleaseMin);
        slow = target > slow ? attack * slow + (1.0f - attack) * target : slowRelease * slow + (1.0f - slowRelease) * target;

        // Mélange des deux phases dépendant du programme : à faible réduction l'étage lâche vite (la voix respire),
        // à forte réduction il tient (nivellement progressif, pas de pompage). 50 / 50 au repos, jusqu'à 35 / 65.
        const auto slowShare = 0.5f + 0.08f * depth;
        return (1.0f - slowShare) * fast + slowShare * slow;
    }

    // Coloration « chaude » : un peu d'harmonique 2 (paire, ronde, façon lampe) et un peu d'harmonique 3 réduite (impaire,
    // qui arrondit les crêtes sans durcir). Polynôme à gain unité en 0, monotone pour tout drive <= 1 sur la plage bornée,
    // sans racine carrée ni retard (les deux branches restent alignées). drive = 0 : identité exacte.
    // L'harmonique 2 crée une composante continue qui suit l'enveloppe : elle est retirée par un passe-haut très bas
    // (DC blocker) dans la chaîne, après ce façonnage.
    static float saturate (float x, float drive) noexcept
    {
        if (drive <= 0.0f)
            return x;

        const auto c3 = 0.05f * drive;  // harmonique 3, réduite (moins d'arêtes qu'avant : 0,05 au lieu de 0,08)
        const auto c2 = 0.035f * drive;  // harmonique 2, chaleur paire
        const auto clamped = juce::jlimit (-2.0f, 2.0f, x);
        return clamped - c3 * clamped * clamped * clamped + c2 * clamped * clamped;
    }

    // Intensité de saturation pour une réduction donnée (dB) : rien sans compression, le maximum vers 12 dB.
    float driveFor (float reductionDb) const noexcept
    {
        return settings.saturation * juce::jlimit (0.0f, 1.0f, reductionDb / 12.0f);
    }

private:
    double sampleRate = 48000.0;
    Settings settings;
    Dynamics::Curve curve;
    float rmsCoefficient = 0.0f, attack = 0.0f, fastRelease = 0.0f, slowReleaseMin = 0.0f, slowReleaseMax = 0.0f;
    float meanSquare = 0.0f, fast = 0.0f, slow = 0.0f;
};
