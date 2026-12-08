#pragma once

#include <juce_audio_basics/juce_audio_basics.h>

#include <array>
#include <cmath>

// BRIGHTNESS (brief V2 § 4) : un seul réglage 0..1 qui éclaircit la voix, placé après les compressions et avant la
// compensation de niveau. Deux bandes pilotées ensemble, gains proportionnels au réglage :
//   - plateau haut à 6 kHz (pente S = 1, sans bosse) : 0 dB à 0 %, +5 dB à 100 % ;
//   - cloche large à 380 Hz (Q 0,7 : encore -1,2 dB vers 130 Hz à 100 %, sans résonance) : 0 dB à 0 %, -5 dB à 100 %.
// Aucun mode d'assombrissement. À 0 % les filtres sont contournés (la sortie est l'entrée, au bit près) ; quand on
// revient à 0 %, ils tournent encore 100 ms (leur mémoire s'éteint, gains déjà nuls) avant d'être contournés.
// Biquads RBJ en forme directe II transposée, aucun retard (latence 0). Coefficients recalculés tous les 32
// échantillons depuis le réglage lissé (50 ms), sur une grille continue : même résultat quelle que soit la taille des
// blocs. Aucune allocation.
class Brightness
{
public:
    static constexpr float shelfHz = 6000.0f, shelfMaxDb = 5.0f;
    static constexpr float bellHz = 380.0f, bellQ = 0.7f, bellMaxDb = -5.0f;
    static constexpr int controlInterval = 32;

    void prepare (double newSampleRate) noexcept
    {
        sampleRate = newSampleRate;
        amount.reset (sampleRate, 0.05);
        tailLength = juce::roundToInt (0.1 * sampleRate);
        reset();
    }

    void reset() noexcept
    {
        amount.setCurrentAndTargetValue (amount.getTargetValue());
        clearStates();
        countdown = 0;
        designed = -1.0f;
        tail = amount.getTargetValue() > 0.0f ? tailLength : 0;
    }

    // 0..1 (appelé à chaque bloc).
    void setAmount (float value) noexcept
    {
        value = juce::jlimit (0.0f, 1.0f, value);

        if (value > 0.0f && ! isActive())
        {
            clearStates();  // les filtres repartent d'une mémoire vide
            countdown = 0;
            designed = -1.0f;
        }

        amount.setTargetValue (value);

        if (value > 0.0f)
            tail = tailLength;
    }

    float getTarget() const noexcept { return amount.getTargetValue(); }

    // Les filtres tournent (réglage au-dessus de 0, en train de glisser, ou fin de mémoire après le retour à 0).
    bool isActive() const noexcept { return amount.getTargetValue() > 0.0f || amount.isSmoothing() || tail > 0; }

    // Traite en place 1 ou 2 canaux.
    void process (float* const* channels, int numChannels, int numSamples) noexcept
    {
        if (! isActive())
            return;

        for (int start = 0; start < numSamples;)
        {
            if (countdown <= 0)
            {
                countdown = controlInterval;
                const auto value = amount.isSmoothing() ? amount.skip (controlInterval) : amount.getTargetValue();

                if (value != designed)
                {
                    design (value);
                    designed = value;
                }
            }

            const auto length = juce::jmin (countdown, numSamples - start);

            for (int c = 0; c < numChannels; ++c)
            {
                auto* x = channels[c] + start;
                auto& s = shelf[(size_t) c];
                auto& b = bell[(size_t) c];

                for (int i = 0; i < length; ++i)
                    x[i] = s.run (shelfCoefficients, b.run (bellCoefficients, x[i]));
            }

            countdown -= length;
            start += length;

            // Revenu à 0 % : la mémoire des filtres s'éteint pendant 100 ms, puis ils sont contournés.
            if (amount.getTargetValue() <= 0.0f && ! amount.isSmoothing())
            {
                tail -= length;

                if (tail <= 0)
                {
                    tail = 0;
                    clearStates();
                    return;
                }
            }
        }
    }

    // Gain (dB) des deux bandes pour un réglage donné (0..1).
    static float shelfDbFor (float value) noexcept { return shelfMaxDb * value; }
    static float bellDbFor (float value) noexcept { return bellMaxDb * value; }

private:
    struct Coefficients
    {
        float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
    };

    struct State
    {
        float z1 = 0, z2 = 0;

        float run (const Coefficients& k, float x) noexcept
        {
            const auto y = k.b0 * x + z1;
            z1 = k.b1 * x - k.a1 * y + z2;
            z2 = k.b2 * x - k.a2 * y;
            return y;
        }
    };

    void clearStates() noexcept
    {
        for (auto* s : { &shelf, &bell })
            for (auto& st : *s)
                st = {};
    }

    // Formules RBJ (Audio EQ Cookbook), calculées en double. Gain 0 dB : b = a, le filtre est l'identité.
    void design (float value) noexcept
    {
        const auto pi = juce::MathConstants<double>::pi;

        {
            const auto a = std::pow (10.0, shelfDbFor (value) / 40.0);
            const auto w = 2.0 * pi * shelfHz / sampleRate;
            const auto cw = std::cos (w), alpha = std::sin (w) / 2.0 * std::sqrt (2.0);  // S = 1
            const auto sa = 2.0 * std::sqrt (a) * alpha;
            const auto a0 = (a + 1.0) - (a - 1.0) * cw + sa;
            shelfCoefficients.b0 = (float) (a * ((a + 1.0) + (a - 1.0) * cw + sa) / a0);
            shelfCoefficients.b1 = (float) (-2.0 * a * ((a - 1.0) + (a + 1.0) * cw) / a0);
            shelfCoefficients.b2 = (float) (a * ((a + 1.0) + (a - 1.0) * cw - sa) / a0);
            shelfCoefficients.a1 = (float) (2.0 * ((a - 1.0) - (a + 1.0) * cw) / a0);
            shelfCoefficients.a2 = (float) (((a + 1.0) - (a - 1.0) * cw - sa) / a0);
        }
        {
            const auto a = std::pow (10.0, bellDbFor (value) / 40.0);
            const auto w = 2.0 * pi * bellHz / sampleRate;
            const auto cw = std::cos (w), alpha = std::sin (w) / (2.0 * bellQ);
            const auto a0 = 1.0 + alpha / a;
            bellCoefficients.b0 = (float) ((1.0 + alpha * a) / a0);
            bellCoefficients.b1 = (float) (-2.0 * cw / a0);
            bellCoefficients.b2 = (float) ((1.0 - alpha * a) / a0);
            bellCoefficients.a1 = (float) (-2.0 * cw / a0);
            bellCoefficients.a2 = (float) ((1.0 - alpha / a) / a0);
        }
    }

    double sampleRate = 48000.0;
    juce::SmoothedValue<float> amount { 0.0f };
    Coefficients shelfCoefficients, bellCoefficients;
    std::array<State, 2> shelf {}, bell {};
    int countdown = 0, tail = 0, tailLength = 4800;
    float designed = -1.0f;
};
