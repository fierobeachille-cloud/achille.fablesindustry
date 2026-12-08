#pragma once

#include "Dynamics.h"  // Calyx : courbes et détecteurs en dB (partagés)

#include <array>

// Ducking sélectif (brief §6) : calculé sur l'ENTRÉE voix, jamais sur la somme wet ni sur la sortie du plugin.
// Le rack demande une réduction de base (dB) par échantillon, puis chaque branche autorisée l'applique avec son poids :
// Reverb 100 %, Delay 85 %, Slap 30 % (dégagement léger). Doubler, Mod, Color et Pitch ne la reçoivent jamais.
//
// Détecteur : crête de l'entrée, attaque 4 ms, maintien 80 ms, retour 380 ms (la queue revient entre les phrases, pas
// entre les syllabes). Mode FAST (DUCK SPEED, 0.2.0, pour les flows rapides) : maintien 20 ms, retour 45 ms, lissage
// plus court, et la réduction s'arrête dès que la voix est 16 dB sous sa référence (au lieu de 30) : la réverb revient
// entre les mots au lieu de rester baissée. Adaptatif au niveau : une référence suit lentement les crêtes de la voix (montée rapide, descente
// de 3 dB/s) ; la réduction monte de 0 à 100 % quand l'enveloppe passe de 30 dB à 8 dB sous cette référence. Une voix
// à -30 dBFS ou à -8 dBFS donne donc le même ducking. Sous -60 dBFS : rien (le bruit de fond ne fait pas ducker).
// La réduction elle-même est lissée (Dynamics::SmoothDecoupled de Calyx) : pas de pompage brusque.
class Ducker
{
public:
    // Réduction maximale (DUCK 100 %) pour une branche de poids 1 : perceptible mais musicale.
    static constexpr float maxReductionDb = 12.0f;

    void prepare (double newSampleRate) noexcept
    {
        sampleRate = newSampleRate;
        envAttack = Dynamics::coefficient (4.0f, sampleRate);
        referenceFall = 3.0f / (float) sampleRate;  // dB par échantillon
        smoother.attack = Dynamics::coefficient (25.0f, sampleRate);
        smoother.slowWeight = 0.35f;
        smoother.slowDepthDb = 6.0f;
        fast = ! fast;
        setFast (! fast);
        reset();
    }

    void setFast (bool shouldBeFast) noexcept
    {
        if (shouldBeFast == fast)
            return;

        fast = shouldBeFast;
        envRelease = Dynamics::coefficient (fast ? 45.0f : 380.0f, sampleRate);
        holdSamples = (int) std::round ((fast ? 0.02 : 0.08) * sampleRate);
        hold = juce::jmin (hold, holdSamples);
        smoother.release = Dynamics::coefficient (fast ? 30.0f : 220.0f, sampleRate);
        smoother.slowRelease = Dynamics::coefficient (fast ? 80.0f : 700.0f, sampleRate);
        floorBelowReferenceDb = fast ? 16.0f : 30.0f;
        activityRangeDb = fast ? 12.0f : 22.0f;
    }

    void reset() noexcept
    {
        envelope = 0.0f;
        hold = 0;
        referenceDb = -30.0f;
        smoother.reset();
        lastReductionDb = 0.0f;
    }

    // Calcule la réduction de base (dB, >= 0) pour chaque échantillon. amount = DUCK (0..1).
    // input : voix (canaux 1 ou 2), reductionDb : tableau de sortie de numSamples valeurs.
    void process (const float* const* input, int numChannels, int numSamples, float amount, float* reductionDb) noexcept
    {
        const auto depth = maxReductionDb * juce::jlimit (0.0f, 1.0f, amount);

        for (int i = 0; i < numSamples; ++i)
        {
            float peak = 0.0f;

            for (int c = 0; c < numChannels; ++c)
                peak = juce::jmax (peak, std::abs (input[c][i]));

            if (peak >= envelope)
            {
                envelope = envAttack * envelope + (1.0f - envAttack) * peak;
                hold = holdSamples;
            }
            else if (hold > 0)
            {
                --hold;
            }
            else
            {
                envelope = envRelease * envelope + (1.0f - envRelease) * peak;
            }

            const auto envDb = Dynamics::gainToDb (envelope);

            // Référence de niveau de la voix : suit les crêtes vers le haut, redescend lentement.
            if (envDb > referenceDb)
                referenceDb += 0.01f * (envDb - referenceDb);
            else
                referenceDb = juce::jmax (-60.0f, referenceDb - referenceFall);

            float activity = 0.0f;

            if (envDb > -60.0f)
                activity = juce::jlimit (0.0f, 1.0f, (envDb - (referenceDb - floorBelowReferenceDb)) / activityRangeDb);

            activity = activity * activity * (3.0f - 2.0f * activity);  // courbe en S
            lastReductionDb = smoother.process (depth * activity);
            reductionDb[i] = lastReductionDb;
        }
    }

    float getLastReductionDb() const noexcept { return lastReductionDb; }

    // Poids par branche (brief §6).
    static constexpr float reverbWeight = 1.0f, delayWeight = 0.85f, slapWeight = 0.3f;

private:
    double sampleRate = 48000.0;
    bool fast = false;
    float floorBelowReferenceDb = 30.0f, activityRangeDb = 22.0f;
    float envAttack = 0.0f, envRelease = 0.0f, envelope = 0.0f;
    int holdSamples = 0, hold = 0;
    float referenceDb = -30.0f, referenceFall = 0.0f;
    Dynamics::SmoothDecoupled smoother;
    float lastReductionDb = 0.0f;
};
