#pragma once

#include "Dynamics.h"

// Limiteur de pics de la branche parallèle : réaction rapide (~0,3 ms) mais douce (genou large 8 dB, rapport 12:1 au lieu
// d'un quasi-brickwall), maintien court, retour en deux phases, et un plafond instantané 3 dB au-dessus du seuil qui
// arrondit sur l'échantillon même ce que l'enveloppe n'a pas eu le temps d'attraper. Sans anticipation.
// Avant ces ajouts, il encaissait seul les transitoires (9 à 11 dB en 0,3 ms, retour en 60 ms) : un va-et-vient de gain
// à la cadence des syllabes dans une branche mélangée jusqu'à 42 %, qui s'entendait comme de l'agressivité
// (docs/reports/analyse-dsp.md). Ce n'est ni un « brickwall » ni un « true peak ». Jamais d'écrêtage : il ne fait que
// baisser un gain.
class PeakLimiter
{
public:
    void prepare (double sampleRate) noexcept
    {
        detector.attack = Dynamics::coefficient (0.3f, sampleRate);
        detector.release = Dynamics::coefficient (60.0f, sampleRate);
        detector.slowRelease = Dynamics::coefficient (260.0f, sampleRate);
        detector.slowWeight = 0.5f;
        detector.slowDepthDb = 6.0f;
        detector.holdSamples = juce::jmax (0, juce::roundToInt (0.0015 * sampleRate));  // 1,5 ms
        reset();
    }

    void setThreshold (float db) noexcept
    {
        thresholdDb = db;
        curve.set (db, 12.0f, 8.0f);
        ceiling.set (12.0f, 6.0f, 12.0f);  // genou de 6 dB, posé sur la crête que le limiteur tient déjà
    }

    void reset() noexcept { detector.reset(); }

    float processDb (float levelDb) noexcept
    {
        const auto smoothed = detector.process (curve.reduction (levelDb));
        return smoothed + ceiling.extraDb (levelDb - smoothed, thresholdDb, smoothed);
    }

    float process (float linkedPeak) noexcept { return processDb (Dynamics::gainToDb (linkedPeak)); }

private:
    float thresholdDb = 0.0f;
    Dynamics::Curve curve;
    Dynamics::SmoothDecoupled detector;
    Dynamics::InstantCeiling ceiling;
};
