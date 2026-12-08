#pragma once

#include "FetStage.h"
#include "OptoStage.h"
#include "ParallelStage.h"

#include <array>
#include <atomic>

// La chaîne de la fiche (§ 03) : FET -> partage -> (OPTO || PARALLEL + limiteur) -> mélange Main x (1 - b) + Parallel x b.
// Tout est un gain appliqué au même échantillon dans les deux branches : aucun retard, aucun décalage entre branches,
// latence 0. Détection liée : un seul gain pour L et R. Le signal entrant est déjà passé par le trim INPUT.
class CompressorChain
{
public:
    struct Settings
    {
        FetStage::Settings fet;
        OptoStage::Settings opto;
        ParallelStage::Settings parallel;
        float blend = 0.0f;  // part de la branche parallèle, 0..0,45
    };

    // Réductions de gain par échantillon (dB), pour les tests et la calibration. nullptr = pas de trace.
    struct Trace
    {
        float* fet = nullptr;
        float* opto = nullptr;
        float* parallel = nullptr;  // compresseur de la branche
        float* limiter = nullptr;   // limiteur de la branche
        float* mainOut = nullptr;   // branche principale (OPTO) avant le mélange, canal gauche
        float* parallelOut = nullptr;  // branche parallèle avant le mélange, canal gauche
    };

    void prepare (double sampleRate) noexcept
    {
        fet.prepare (sampleRate);
        opto.prepare (sampleRate);
        parallel.prepare (sampleRate);
        reset();
    }

    void setSettings (const Settings& s) noexcept
    {
        fet.setSettings (s.fet);
        opto.setSettings (s.opto);
        parallel.setSettings (s.parallel);
        blend = juce::jlimit (0.0f, 0.45f, s.blend);
        coloured = s.opto.saturation > 0.0f;  // DC blocker seulement quand la coloration paire est active
    }

    void reset() noexcept
    {
        fet.reset();
        opto.reset();
        parallel.reset();
        dcX = { 0.0f, 0.0f };
        dcY = { 0.0f, 0.0f };
    }

    // Traite en place 1 ou 2 canaux. trace : facultatif (tests).
    void process (float* const* channels, int numChannels, int numSamples, const Trace& trace = {}) noexcept
    {
        const auto stereo = numChannels > 1;
        float fetSum = 0.0f, optoSum = 0.0f, parallelSum = 0.0f;

        for (int i = 0; i < numSamples; ++i)
        {
            const auto l = channels[0][i];
            const auto r = stereo ? channels[1][i] : l;

            // FET sur la crête liée. Les niveaux suivants se déduisent en dB (un seul logarithme pour les trois
            // détecteurs de crête : budget CPU).
            const auto peakDb = Dynamics::gainToDb (juce::jmax (std::abs (l), std::abs (r)));
            const auto fetGr = fet.processDb (peakDb);
            const auto fetGain = Dynamics::dbToGain (-fetGr);
            const auto fl = l * fetGain, fr = r * fetGain;

            // Branche A : OPTO sur le carré moyen lié, puis coloration chaude à gain unité, puis passe-haut très bas
            // (DC blocker) qui retire la composante continue de l'harmonique 2 sans toucher la bande audio.
            const auto optoGr = opto.process (0.5f * (fl * fl + fr * fr));
            const auto optoGain = Dynamics::dbToGain (-optoGr);
            const auto drive = opto.driveFor (optoGr);
            auto al = OptoStage::saturate (fl * optoGain, drive);
            auto ar = OptoStage::saturate (fr * optoGain, drive);

            if (coloured)  // sans coloration, l'étage OPTO est transparent au bit près (pas de passe-haut)
            {
                al = blockDc (0, al);
                ar = blockDc (1, ar);
            }

            // Branche B : PARALLEL (compresseur rapide puis limiteur de pics), prélevée au même point que l'OPTO.
            const auto branchDb = peakDb - fetGr;
            const auto compGr = parallel.compressDb (branchDb);
            const auto limGr = parallel.limitDb (branchDb - compGr + parallel.getMakeupDb());
            const auto parallelGain = Dynamics::dbToGain (parallel.getMakeupDb() - compGr - limGr);

            channels[0][i] = (1.0f - blend) * al + blend * fl * parallelGain;

            if (stereo)
                channels[1][i] = (1.0f - blend) * ar + blend * fr * parallelGain;

            if (trace.fet != nullptr) trace.fet[i] = fetGr;
            if (trace.opto != nullptr) trace.opto[i] = optoGr;
            if (trace.parallel != nullptr) trace.parallel[i] = compGr;
            if (trace.limiter != nullptr) trace.limiter[i] = limGr;
            if (trace.mainOut != nullptr) trace.mainOut[i] = al;
            if (trace.parallelOut != nullptr) trace.parallelOut[i] = fl * parallelGain;

            fetSum += fetGr;
            optoSum += optoGr;
            parallelSum += compGr + limGr;
        }

        // Moyenne du bloc pour l'interface (fleur) : lue par atomiques, jamais de lock.
        if (numSamples > 0)
        {
            const auto n = (float) numSamples;
            fetReduction.store (fetSum / n, std::memory_order_relaxed);
            optoReduction.store (optoSum / n, std::memory_order_relaxed);
            parallelReduction.store (parallelSum / n, std::memory_order_relaxed);
        }
    }

    // Réduction moyenne pondérée de la chaîne (dB) : FET + OPTO de la branche principale, et la branche parallèle
    // selon sa part dans le mélange. Sert à la fleur (une indication, pas une mesure du volume).
    float getAverageReduction() const noexcept
    {
        const auto main = fetReduction.load (std::memory_order_relaxed) + optoReduction.load (std::memory_order_relaxed);
        const auto par = fetReduction.load (std::memory_order_relaxed) + parallelReduction.load (std::memory_order_relaxed);
        return (1.0f - blend) * main + blend * par;
    }

    float getFetReduction() const noexcept { return fetReduction.load (std::memory_order_relaxed); }
    float getOptoReduction() const noexcept { return optoReduction.load (std::memory_order_relaxed); }
    float getParallelReduction() const noexcept { return parallelReduction.load (std::memory_order_relaxed); }

private:
    // Passe-haut du 1er ordre à ~5 Hz (DC blocker) : retire la composante continue créée par l'harmonique 2 de la
    // coloration. Transparent dans la bande audio (déphasage négligeable au-dessus de 20 Hz), appliqué identiquement aux
    // deux canaux : aucun décalage entre branches.
    float blockDc (int channel, float x) noexcept
    {
        constexpr float r = 0.99968f;  // pôle ~5 Hz à 48 kHz
        const auto y = x - dcX[(size_t) channel] + r * dcY[(size_t) channel];
        dcX[(size_t) channel] = x;
        dcY[(size_t) channel] = y;
        return y;
    }

    FetStage fet;
    OptoStage opto;
    ParallelStage parallel;
    float blend = 0.0f;
    bool coloured = false;
    std::array<float, 2> dcX { 0.0f, 0.0f }, dcY { 0.0f, 0.0f };
    std::atomic<float> fetReduction { 0.0f }, optoReduction { 0.0f }, parallelReduction { 0.0f };
};
