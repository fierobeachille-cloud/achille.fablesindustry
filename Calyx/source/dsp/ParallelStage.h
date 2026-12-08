#pragma once

#include "Dynamics.h"
#include "PeakLimiter.h"

// Étage 3, PARALLEL : densité, prélevée juste après le FET. Compresseur numérique rapide (rapport 8:1 à 12:1,
// attaque 1 à 5 ms, release 60 à 160 ms) sur la crête liée, avec maintien court et retour en deux phases pour que la
// densité ne reparte pas à chaque syllabe ; gain de rattrapage (la branche revient au niveau de la branche principale :
// le mélange ajoute de la densité au lieu de baisser le volume), puis limiteur de pics sans anticipation.
class ParallelStage
{
public:
    struct Settings
    {
        float thresholdDb = 0.0f, ratio = 8.0f, kneeDb = 4.0f, attackMs = 2.0f, releaseMs = 100.0f;
        float holdMs = 0.0f, slowReleaseMs = 0.0f, slowWeight = 0.0f;
        float makeupDb = 0.0f;              // rattrapage de la branche (calibré avec les seuils, voir MacroCurves)
        float limiterThresholdDb = -6.0f;   // dBFS, après le rattrapage
    };

    void prepare (double newSampleRate) noexcept
    {
        sampleRate = newSampleRate;
        limiter.prepare (sampleRate);
        setSettings (settings);
        reset();
    }

    void setSettings (const Settings& s) noexcept
    {
        settings = s;
        curve.set (s.thresholdDb, s.ratio, s.kneeDb);
        detector.attack = Dynamics::coefficient (s.attackMs, sampleRate);
        detector.release = Dynamics::coefficient (s.releaseMs, sampleRate);
        detector.slowRelease = Dynamics::coefficient (s.slowReleaseMs, sampleRate);
        detector.slowWeight = s.slowWeight;
        detector.holdSamples = juce::jmax (0, juce::roundToInt (0.001 * s.holdMs * sampleRate));
        limiter.setThreshold (s.limiterThresholdDb);
    }

    void reset() noexcept
    {
        detector.reset();
        limiter.reset();
    }

    // Réduction du compresseur (dB) pour le niveau de crête lié de l'entrée de la branche (dBFS).
    float compressDb (float levelDb) noexcept
    {
        return detector.process (curve.reduction (levelDb));
    }

    // Réduction du limiteur (dB) pour le niveau de crête lié après le compresseur et le rattrapage (dBFS).
    float limitDb (float levelDb) noexcept { return limiter.processDb (levelDb); }

    float getMakeupDb() const noexcept { return settings.makeupDb; }

private:
    double sampleRate = 48000.0;
    Settings settings;
    Dynamics::Curve curve;
    Dynamics::SmoothDecoupled detector;
    PeakLimiter limiter;
};
