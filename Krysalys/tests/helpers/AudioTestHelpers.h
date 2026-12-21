#pragma once

// Outils communs aux tests : signal de test, mesures (niveau, crête, « courbure » pour repérer les clics),
// processeur prêt à jouer, réglage de paramètres.

#include "PluginProcessor.h"

#include <functional>
#include <memory>

namespace TestAudio
{
    constexpr double defaultRate = 48000.0;
    constexpr int defaultBlock = 512;

    // Accord tenu (do mi sol si, registre de mélodie), en sinus (doux, pour repérer les clics)
    // ou en dents de scie (riche en harmoniques).
    struct Source
    {
        bool saw = false;
        double sampleRate = defaultRate;
        double phase[4] {};
        static constexpr double freqs[4] { 261.63, 329.63, 392.0, 493.88 };

        void fill (juce::AudioBuffer<float>& buffer, int numSamples)
        {
            for (int i = 0; i < numSamples; ++i)
            {
                float l = 0.0f, r = 0.0f;

                for (int n = 0; n < 4; ++n)
                {
                    phase[n] += freqs[n] / sampleRate;
                    phase[n] -= std::floor (phase[n]);
                    const auto v = saw ? (float) (2.0 * phase[n] - 1.0)
                                       : (float) std::sin (juce::MathConstants<double>::twoPi * phase[n]);
                    (n % 2 == 0 ? l : r) += 0.22f * v;
                    (n % 2 == 0 ? r : l) += 0.12f * v;
                }

                buffer.setSample (0, i, l);

                if (buffer.getNumChannels() > 1)
                    buffer.setSample (1, i, r);
            }
        }
    };

    struct Stats
    {
        double inSquares = 0.0, outSquares = 0.0;
        float peak = 0.0f;
        float maxCurvature = 0.0f;  // |x[n] - 2x[n-1] + x[n-2]| max : un clic le fait bondir
        bool finite = true;
        float prev1[2] {}, prev2[2] {};

        double gainDb() const { return 10.0 * std::log10 ((outSquares + 1e-20) / (inSquares + 1e-20)); }

        // Une fenêtre qui suit une autre reprend ses derniers échantillons : pas de faux pic au début.
        void continueFrom (const Stats& previous)
        {
            std::copy (std::begin (previous.prev1), std::end (previous.prev1), std::begin (prev1));
            std::copy (std::begin (previous.prev2), std::end (previous.prev2), std::begin (prev2));
        }
    };

    inline int blocksFor (double seconds, double rate = defaultRate, int blockSize = defaultBlock)
    {
        return (int) (seconds * rate / blockSize);
    }

    // Fait passer numBlocks blocs de la source dans le processeur et mesure la sortie.
    // Source nulle = silence en entrée.
    inline void process (ChrysalisProcessor& p, Source* source, int numBlocks, Stats& stats,
                         int blockSize = defaultBlock, const std::function<void (int)>& beforeBlock = {})
    {
        juce::AudioBuffer<float> buffer (2, juce::jmax (1, blockSize));
        juce::MidiBuffer midi;

        for (int b = 0; b < numBlocks; ++b)
        {
            if (beforeBlock)
                beforeBlock (b);

            buffer.setSize (2, blockSize, false, false, true);

            if (source != nullptr)
                source->fill (buffer, blockSize);
            else
                buffer.clear();

            for (int ch = 0; ch < 2; ++ch)
                for (int i = 0; i < blockSize; ++i)
                    stats.inSquares += buffer.getSample (ch, i) * buffer.getSample (ch, i);

            p.processBlock (buffer, midi);

            for (int ch = 0; ch < 2; ++ch)
            {
                for (int i = 0; i < blockSize; ++i)
                {
                    const auto x = buffer.getSample (ch, i);

                    if (! std::isfinite (x))
                        stats.finite = false;

                    stats.outSquares += x * x;
                    stats.peak = juce::jmax (stats.peak, std::abs (x));
                    stats.maxCurvature = juce::jmax (stats.maxCurvature, std::abs (x - 2.0f * stats.prev1[ch] + stats.prev2[ch]));
                    stats.prev2[ch] = stats.prev1[ch];
                    stats.prev1[ch] = x;
                }
            }
        }
    }

    inline void set (ChrysalisProcessor& p, const juce::String& id, float value)
    {
        auto* param = p.apvts.getParameter (id);
        jassert (param != nullptr);

        if (param != nullptr)
            param->setValueNotifyingHost (param->convertTo0to1 (value));
    }

    inline std::unique_ptr<ChrysalisProcessor> makeProcessor (double rate = defaultRate, int blockSize = defaultBlock)
    {
        auto p = std::make_unique<ChrysalisProcessor>();
        p->setRateAndBufferSizeDetails (rate, blockSize);
        p->prepareToPlay (rate, blockSize);
        return p;
    }

    inline void loadPreset (ChrysalisProcessor& p, const juce::String& name)
    {
        auto& presets = p.getPresets();

        for (int i = 0; i < presets.getNumPresets(); ++i)
            if (presets.getName (i) == name)
                presets.load (i);
    }

    // Réglage stable, puis changement : rapport entre la « courbure » max pendant la transition
    // et celle du régime stable avant / après. Un vrai clic donne des dizaines de fois plus.
    inline float transitionRatio (const std::function<void (ChrysalisProcessor&)>& setup,
                                  const std::function<void (ChrysalisProcessor&)>& change,
                                  bool& finite)
    {
        auto p = makeProcessor();
        setup (*p);

        Source source;
        Stats settle, before, during, after;

        process (*p, &source, blocksFor (1.0), settle);
        before.continueFrom (settle);
        process (*p, &source, blocksFor (0.5), before);
        change (*p);
        during.continueFrom (before);
        process (*p, &source, blocksFor (0.3), during);
        after.continueFrom (during);
        process (*p, &source, blocksFor (1.0), after);

        finite = before.finite && during.finite && after.finite;
        const auto steady = juce::jmax (before.maxCurvature, after.maxCurvature);
        return during.maxCurvature / juce::jmax (1e-6f, steady);
    }

    // Seuil de « clic » : bien au-dessus d'un glissé de hauteur ou d'un filtre qui bouge (1 à 3 fois),
    // bien en dessous d'un vrai clic (des dizaines de fois).
    constexpr float clickThreshold = 4.0f;
}
