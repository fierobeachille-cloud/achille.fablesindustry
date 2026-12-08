#pragma once

#include "dsp/core/Svf.h"

#include <juce_core/juce_core.h>

#include <array>
#include <cmath>
#include <vector>

// Préparation de la voix avant les effets (audit 0.1.1, points R1 et R4). Deux étages sans latence, sans bouton.

// SendFilter : ce qui part vers les échos, la réverb et le Pitch.
//   1. Coupe-bas 120 Hz (12 dB / octave) : pas de grave ni de souffle de micro dans les traînes.
//   2. De-esser automatique : quand l'énergie au-dessus de 5 kHz (passe-haut 24 dB / octave, sur le centre) domine le
//      signal (un « s », un « ch »), la bande au-dessus de 4 kHz baisse, jusqu'à 12 dB. La détection compare deux
//      énergies (moyennes de quelques millisecondes) : elle ne dépend pas du niveau de la voix, et une attaque brève ne
//      la déclenche pas. Réduction = signal - (1 - g) x passe-haut : sans sifflante, la sortie est le signal filtré.
class SendFilter
{
public:
    static constexpr float lowCutHz = 120.0f, splitHz = 4000.0f, detectHz = 5000.0f;
    static constexpr float thresholdDb = -7.0f, slope = 2.0f, maxReductionDb = 12.0f;

    void prepare (double sampleRate) noexcept
    {
        lowCutCoeffs = Svf::coeffs (lowCutHz, sampleRate);
        splitCoeffs = Svf::coeffs (splitHz, sampleRate);
        detectCoeffs = Svf::coeffs (detectHz, sampleRate);
        attack = std::exp (-1.0f / (0.004f * (float) sampleRate));
        release = std::exp (-1.0f / (0.06f * (float) sampleRate));
        reset();
    }

    void reset() noexcept
    {
        for (auto* f : { &lowCut[0], &lowCut[1], &split[0], &split[1], &detect[0], &detect[1] })
            f->reset();

        envFull = envHigh = 0.0f;
        reduction = 0.0f;
    }

    // in -> out (2 canaux ; out peut être in).
    void process (const float* const* in, float* const* out, int numSamples) noexcept
    {
        for (int i = 0; i < numSamples; ++i)
        {
            float x[2], high[2];

            for (int c = 0; c < 2; ++c)
            {
                x[c] = lowCut[c].highPass (in[c][i], lowCutCoeffs);
                high[c] = split[c].highPass (x[c], splitCoeffs);
            }

            const auto mid = 0.5f * (x[0] + x[1]);
            const auto midHigh = detect[1].highPass (detect[0].highPass (mid, detectCoeffs), detectCoeffs);
            envFull = follow (envFull, mid * mid);
            envHigh = follow (envHigh, midHigh * midHigh);

            float g = 1.0f;

            if (envFull > 1.0e-8f)  // au-dessus de -80 dBFS
            {
                const auto ratioDb = 10.0f * std::log10 ((envHigh + 1.0e-18f) / envFull);
                reduction = juce::jlimit (0.0f, maxReductionDb, (ratioDb - thresholdDb) * slope);
                g = std::pow (10.0f, -0.05f * reduction);
            }
            else
            {
                reduction = 0.0f;
            }

            for (int c = 0; c < 2; ++c)
                out[c][i] = x[c] + (g - 1.0f) * high[c];
        }
    }

    float getReductionDb() const noexcept { return reduction; }

private:
    float follow (float env, float x) const noexcept { return x + (x > env ? attack : release) * (env - x); }

    Svf::Coeffs lowCutCoeffs, splitCoeffs, detectCoeffs;
    std::array<Svf, 2> lowCut, split, detect;
    float attack = 0.0f, release = 0.0f, envFull = 0.0f, envHigh = 0.0f, reduction = 0.0f;
};

// DriveLeveler : le grain du Slap et de COLOR ne doit pas dépendre du niveau d'envoi. Avant ces deux moteurs, la voix est
// ramenée vers -20 dBFS RMS (niveau de calibrage du rack) ; après eux, le gain inverse rend le niveau d'origine. Le
// gain suit lentement (monte en 1 s, baisse en 150 ms : une voix qui démarre fort ne sature pas) et reste figé sous
// -50 dBFS (les silences ne sont pas remontés). Limites : +18 dB, -12 dB.
class DriveLeveler
{
public:
    static constexpr float referenceDb = -20.0f, gateDb = -50.0f, maxBoostDb = 18.0f, maxCutDb = 12.0f;

    void prepare (double sampleRate, int maxBlock)
    {
        const auto sr = (float) sampleRate;
        powerCoeff = 1.0f - std::exp (-1.0f / (0.3f * sr));
        cutCoeff = 1.0f - std::exp (-(float) controlInterval / (0.15f * sr));
        boostCoeff = 1.0f - std::exp (-(float) controlInterval / (1.0f * sr));
        gains.assign ((size_t) juce::jmax (1, maxBlock), 1.0f);
        reset();
    }

    void reset() noexcept
    {
        power = std::pow (10.0f, 0.1f * referenceDb);
        gainDb = 0.0f;
        currentGain = 1.0f;
        countdown = 0;
    }

    // Calcule le gain de chaque échantillon du bloc (lu ensuite par gain() et inverse()).
    void analyse (const float* const* in, int numSamples) noexcept
    {
        for (int i = 0; i < numSamples; ++i)
        {
            power += powerCoeff * (0.5f * (in[0][i] * in[0][i] + in[1][i] * in[1][i]) - power);

            if (--countdown <= 0)
            {
                countdown = controlInterval;
                const auto levelDb = 10.0f * std::log10 (power + 1.0e-12f);

                if (levelDb > gateDb)
                {
                    const auto target = juce::jlimit (-maxCutDb, maxBoostDb, referenceDb - levelDb);
                    gainDb += (target < gainDb ? cutCoeff : boostCoeff) * (target - gainDb);
                }

                step = (std::pow (10.0f, 0.05f * gainDb) - currentGain) / (float) controlInterval;
            }

            currentGain += step;
            gains[(size_t) i] = currentGain;
        }
    }

    // dst = src x gain (avant le moteur), dst *= 1 / gain (après).
    void applyGain (const float* const* src, float* const* dst, int numSamples) const noexcept
    {
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < numSamples; ++i)
                dst[c][i] = src[c][i] * gains[(size_t) i];
    }

    void applyInverse (float* const* data, int numSamples) const noexcept
    {
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < numSamples; ++i)
                data[c][i] /= gains[(size_t) i];
    }

    float getGainDb() const noexcept { return gainDb; }

private:
    static constexpr int controlInterval = 32;

    std::vector<float> gains;
    float power = 0.0f, powerCoeff = 0.0f, cutCoeff = 0.0f, boostCoeff = 0.0f;
    float gainDb = 0.0f, currentGain = 1.0f, step = 0.0f;
    int countdown = 0;
};
