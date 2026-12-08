#pragma once

#include <juce_audio_basics/juce_audio_basics.h>

#include "MacroCurves.h"    // Calyx : tables de points (Fritsch-Carlson) et tables de la branche PARALLEL
#include "ParallelStage.h"  // Calyx : compresseur de densité + limiteur de pics, sans anticipation

#include <array>
#include <atomic>

// COMP (brief §7) : un seul knob 0..100 %, après la somme wet et avant OUTPUT. Ce n'est pas le Pumper de Chrysalis.
// Adaptation « en send » de l'algorithme de Calyx (demande d'Achille : pas d'étages OPTO ni FET) :
//   0. RÉFÉRENCE : le niveau d'un aux dépend du send ; les seuils sont donc relatifs au niveau du bus (crêtes suivies en
//      ~0,4 s, redescente de 2 dB/s, plancher -50 dBFS). Même geste sur COMP = même compression, quel que soit le send.
//   1. COLLE : un compresseur de bus doux sur toute la somme wet (seuil 3 à 16 dB sous la référence, genou de 8 dB,
//      rapport 1,5:1 à 4:1, attaque 4 à 1 ms, retour 150 à 70 ms en deux phases de Calyx) : il homogénéise les effets
//      entre eux et tient les pics sans écraser.
//   2. DENSITÉ : l'étage PARALLEL de Calyx tel quel (ParallelStage : 8:1 à 12:1, maintien court, retour en deux phases,
//      rattrapage, limiteur de pics doux), ses tables d'origine (MacroCurves), mélangé de 0 à 35 % à la somme collée.
//   3. RATTRAPAGE : la puissance moyenne avant et après compression est suivie (~0,4 s, seulement quand il y a du signal)
//      et 90 % de la perte est rendue (15 dB au plus). Le niveau ressenti reste presque le même quand COMP monte (première
//      version : rattrapage en dB moyen, trop timide, -6 à -8 dB à 100 % : les effets semblaient s'éteindre). Ce n'est pas
//      une normalisation : seule la perte due au COMP est compensée, OUTPUT reste libre.
// COMP = 0 % : chemin traité contourné, nul exact. Les transitions 0 <-> > 0 sont fondues (20 ms). Latence nulle.
class BusComp
{
public:
    void prepare (double newSampleRate) noexcept
    {
        sampleRate = newSampleRate;
        parallel.prepare (sampleRate);
        engage.reset (sampleRate, 0.02);
        compSmoothed.reset (sampleRate, 0.05);
        makeupCoeff = Dynamics::coefficient (400.0f, sampleRate);
        envelopeRelease = Dynamics::coefficient (80.0f, sampleRate);
        referenceRise = 1.0f - Dynamics::coefficient (400.0f, sampleRate);
        referenceFall = 2.0f / (float) sampleRate;
        reset();
    }

    void reset() noexcept
    {
        glue.reset();
        parallel.reset();
        engage.setCurrentAndTargetValue (target > 0.0f ? 1.0f : 0.0f);
        compSmoothed.setCurrentAndTargetValue (target);
        inputPower = outputPower = 0.0f;
        envelope = 0.0f;
        referenceDb = -20.0f;
        applySettings (target);
    }

    void setAmount (float amount01) noexcept { target = juce::jlimit (0.0f, 1.0f, amount01); }

    // Traite en place (1 ou 2 canaux, détection liée).
    void process (float* const* data, int numChannels, int numSamples) noexcept
    {
        engage.setTargetValue (target > 0.0f ? 1.0f : 0.0f);
        compSmoothed.setTargetValue (target);

        if (! engage.isSmoothing() && engage.getTargetValue() == 0.0f)
        {
            reduction.store (0.0f, std::memory_order_relaxed);
            return;  // 0 % : nul exact
        }

        float reductionSum = 0.0f;

        for (int i = 0; i < numSamples; ++i)
        {
            if (i % controlInterval == 0 && compSmoothed.isSmoothing())
                applySettings (compSmoothed.skip (juce::jmin (controlInterval, numSamples - i)));

            const auto mix = engage.getNextValue();

            float peak = 0.0f;

            for (int c = 0; c < numChannels; ++c)
                peak = juce::jmax (peak, std::abs (data[c][i]));

            const auto levelDb = Dynamics::gainToDb (peak);

            // 0. Référence de niveau du bus.
            envelope = juce::jmax (peak, envelope * envelopeRelease);
            const auto envelopeDb = Dynamics::gainToDb (envelope);

            if (envelopeDb > referenceDb)
                referenceDb += referenceRise * (envelopeDb - referenceDb);
            else
                referenceDb = juce::jmax (minReferenceDb, referenceDb - referenceFall);

            const auto relativeDb = levelDb - referenceDb;

            // 1. Colle (seuil relatif à la référence).
            const auto glueGr = glue.process (glueCurve.reduction (relativeDb));

            // 2. Densité (étage PARALLEL de Calyx), sur le signal collé, ramené à l'échelle de ses tables : la référence du
            //    bus y vaut calyxReferenceDb (crêtes d'une voix à -18 dBFS RMS, le niveau visé par Calyx).
            const auto gluedDb = relativeDb - glueGr + calyxReferenceDb;
            const auto compGr = parallel.compressDb (gluedDb);
            const auto limGr = parallel.limitDb (gluedDb - compGr + parallel.getMakeupDb());
            const auto parallelGain = Dynamics::dbToGain (parallel.getMakeupDb() - compGr - limGr);

            const auto glueGain = Dynamics::dbToGain (-glueGr);
            const auto combined = glueGain * ((1.0f - blend) + blend * parallelGain);

            // 3. Rattrapage : puissance avant / après, suivie quand il y a du signal.
            if (peak > 1.0e-4f)
            {
                const auto power = peak * peak;
                inputPower = makeupCoeff * inputPower + (1.0f - makeupCoeff) * power;
                outputPower = makeupCoeff * outputPower + (1.0f - makeupCoeff) * power * combined * combined;
            }

            const auto lossDb = outputPower > 1.0e-12f ? Dynamics::powerToDb (inputPower / outputPower) : 0.0f;
            const auto makeup = Dynamics::dbToGain (juce::jlimit (0.0f, maxMakeupDb, 0.9f * lossDb));
            const auto gain = 1.0f + mix * (combined * makeup - 1.0f);

            for (int c = 0; c < numChannels; ++c)
                data[c][i] *= gain;

            reductionSum += glueGr;
        }

        reduction.store (numSamples > 0 ? reductionSum / (float) numSamples : 0.0f, std::memory_order_relaxed);
    }

    // Réduction moyenne de la colle sur le dernier bloc (dB), pour l'affichage. Lue par l'interface.
    float getReductionDb() const noexcept { return reduction.load (std::memory_order_relaxed); }

    static constexpr float maxMakeupDb = 15.0f;
    static constexpr float calyxReferenceDb = -8.0f, minReferenceDb = -50.0f;

private:
    void applySettings (float amount) noexcept
    {
        using MacroCurves::Table;
        //                                     0 %     30 %    50 %    70 %    85 %    100 %
        static constexpr Table glueThreshold { {  -3.0f,  -6.0f,  -8.5f, -11.0f, -13.5f, -16.0f } };  // dB sous la référence
        static constexpr Table glueRatio     { {   1.5f,   1.8f,   2.2f,   2.8f,   3.3f,   4.0f } };
        static constexpr Table glueAttack    { {   4.0f,   3.0f,   2.2f,   1.6f,   1.2f,   1.0f } };  // ms
        static constexpr Table glueRelease   { { 150.0f, 130.0f, 115.0f, 95.0f,  80.0f,  70.0f } };  // ms
        static constexpr Table glueSlowW     { {   0.0f,  0.10f,  0.16f,  0.22f,  0.26f,  0.30f } };
        static constexpr Table densityBlend  { {   0.0f,  0.08f,  0.15f,  0.22f,  0.28f,  0.35f } };

        glueCurve.set (glueThreshold.at (amount), glueRatio.at (amount), 8.0f);
        glue.attack = Dynamics::coefficient (glueAttack.at (amount), sampleRate);
        glue.release = Dynamics::coefficient (glueRelease.at (amount), sampleRate);
        glue.slowRelease = Dynamics::coefficient (600.0f, sampleRate);
        glue.slowWeight = glueSlowW.at (amount);

        // Étage PARALLEL de Calyx, avec ses propres tables (retour à x 1,15 = la référence du knob RELEASE de Calyx).
        ParallelStage::Settings s;
        s.thresholdDb = MacroCurves::parallelThreshold.at (amount);
        s.ratio = MacroCurves::parallelRatio.at (amount);
        s.kneeDb = 4.0f;
        s.attackMs = MacroCurves::parallelAttack.at (amount);
        s.releaseMs = MacroCurves::referenceRelease * MacroCurves::parallelRelease.at (amount);
        s.holdMs = MacroCurves::parallelHold.at (amount);
        s.slowReleaseMs = MacroCurves::referenceRelease * MacroCurves::parallelSlowRel.at (amount);
        s.slowWeight = MacroCurves::parallelSlowW.at (amount);
        s.makeupDb = MacroCurves::parallelMakeup.at (amount);
        s.limiterThresholdDb = MacroCurves::limiterThreshold.at (amount);
        parallel.setSettings (s);

        blend = densityBlend.at (amount);
    }

    static constexpr int controlInterval = 32;

    double sampleRate = 48000.0;
    float target = 0.0f, blend = 0.0f, inputPower = 0.0f, outputPower = 0.0f, makeupCoeff = 0.0f;
    float envelope = 0.0f, envelopeRelease = 0.0f, referenceDb = -20.0f, referenceRise = 0.0f, referenceFall = 0.0f;
    juce::SmoothedValue<float> engage, compSmoothed;
    Dynamics::Curve glueCurve;
    Dynamics::SmoothDecoupled glue;
    ParallelStage parallel;
    std::atomic<float> reduction { 0.0f };
};
