#pragma once

#include "Dynamics.h"

// Étage 1, FET : attrape les pics. Détecteur de crête sur la voie liée (max |L|, |R|), courbe à genou doux, attaque très
// rapide avec maintien (hold) pour attraper le front du transitoire et le garder sous contrôle, release en deux phases,
// rapport 4:1 à 8:1. Aucune anticipation (latence 0).
// Le hold a deux rôles : la réduction reste engagée juste après l'attaque (moins de transitoires qui fuient) et
// l'enveloppe de détection ne suit plus chaque alternance des graves (moins de distorsion, son plus rond).
// Le retour en deux phases (rapide + lente, poids croissant avec la profondeur) évite le pompage quand l'étage tient
// 15 à 20 dB de réduction.
// Le plafond instantané termine le travail que l'enveloppe ne peut pas faire sans anticipation : il arrondit, sur
// l'échantillon même, ce qui dépasse le niveau installé de l'étage (voir docs/reports/analyse-dsp.md).
class FetStage
{
public:
    struct Settings
    {
        float thresholdDb = 0.0f, ratio = 4.0f, kneeDb = 6.0f, attackMs = 0.5f, releaseMs = 100.0f, holdMs = 0.0f;
        float slowReleaseMs = 0.0f, slowWeight = 0.0f;  // seconde phase de retour (0 : une seule phase)
        float ceilingKneeDb = 0.0f;  // plafond instantané : largeur du genou (0 : désactivé)
    };

    void prepare (double newSampleRate) noexcept
    {
        sampleRate = newSampleRate;
        setSettings (settings);
        reset();
    }

    void setSettings (const Settings& s) noexcept
    {
        settings = s;
        curve.set (s.thresholdDb, s.ratio, s.kneeDb);
        detector.attack = Dynamics::coefficient (s.attackMs, sampleRate);
        detector.release = Dynamics::coefficient (s.releaseMs, sampleRate);
        detector.holdSamples = juce::jmax (0, juce::roundToInt (0.001 * s.holdMs * sampleRate));
        detector.slowRelease = Dynamics::coefficient (s.slowReleaseMs, sampleRate);
        detector.slowWeight = s.slowWeight;

        // Plafond au-dessus de ce que l'étage sort déjà (voir Dynamics::InstantCeiling) : inactif en régime
        // installé, actif seulement sur les dépassements.
        if (s.ceilingKneeDb > 0.0f)
            ceiling.set (s.ratio, s.ceilingKneeDb, s.ratio);
        else
            ceiling.disable();
    }

    void reset() noexcept { detector.reset(); }

    // Réduction de gain (dB) pour le niveau de crête lié de cet échantillon (dBFS) : enveloppe + plafond instantané.
    float processDb (float levelDb) noexcept
    {
        const auto smoothed = detector.process (curve.reduction (levelDb));
        return smoothed + ceiling.extraDb (levelDb - smoothed, settings.thresholdDb, smoothed);
    }

    float process (float linkedPeak) noexcept { return processDb (Dynamics::gainToDb (linkedPeak)); }

private:
    double sampleRate = 48000.0;
    Settings settings;
    Dynamics::Curve curve;
    Dynamics::SmoothDecoupled detector;
    Dynamics::InstantCeiling ceiling;
};
