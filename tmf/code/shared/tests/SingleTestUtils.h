#pragma once

// Outils communs aux tests des plugins seuls : traiter un signal, vérifier le « sec exact », les valeurs finies.
#include <juce_audio_processors/juce_audio_processors.h>
#include <catch2/catch_test_macros.hpp>

namespace SingleTest
{
    inline void setParam (juce::AudioProcessor& p, const juce::String& id, float realValue)
    {
        for (auto* param : p.getParameters())
            if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (param); r != nullptr && r->getParameterID() == id)
            {
                r->setValueNotifyingHost (r->convertTo0to1 (realValue));
                return;
            }
        FAIL ("paramètre introuvable : " << id);
    }

    // Bruit blanc stéréo reproductible (-12 dBFS environ).
    inline juce::AudioBuffer<float> noise (int numSamples, int seed = 1)
    {
        juce::AudioBuffer<float> b (2, numSamples);
        juce::Random r (seed);
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < numSamples; ++i)
                b.setSample (ch, i, (r.nextFloat() * 2.0f - 1.0f) * 0.25f);
        return b;
    }

    // Traite le buffer par blocs de taille fixe (comme un hôte).
    inline void process (juce::AudioProcessor& p, juce::AudioBuffer<float>& b, int block = 512)
    {
        juce::MidiBuffer midi;
        for (int start = 0; start < b.getNumSamples(); start += block)
        {
            const auto n = juce::jmin (block, b.getNumSamples() - start);
            juce::AudioBuffer<float> view (b.getArrayOfWritePointers(), b.getNumChannels(), start, n);
            p.processBlock (view, midi);
        }
    }

    inline bool allFinite (const juce::AudioBuffer<float>& b)
    {
        for (int ch = 0; ch < b.getNumChannels(); ++ch)
            for (int i = 0; i < b.getNumSamples(); ++i)
                if (! std::isfinite (b.getSample (ch, i)))
                    return false;
        return true;
    }

    inline float maxAbsDiff (const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b, int offsetB = 0)
    {
        float m = 0.0f;
        for (int ch = 0; ch < juce::jmin (a.getNumChannels(), b.getNumChannels()); ++ch)
            for (int i = 0; i + offsetB < b.getNumSamples() && i < a.getNumSamples(); ++i)
                m = juce::jmax (m, std::abs (a.getSample (ch, i) - b.getSample (ch, i + offsetB)));
        return m;
    }
}
