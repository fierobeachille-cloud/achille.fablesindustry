// Pitch Shift (catalogue v9 §16, module 14) : fréquence mesurée après transposition (octave, quinte, octave basse),
// niveau tenu, Spread qui écarte gauche et droite, changement d'intervalle sans clic.

#include "helpers/AudioTestHelpers.h"

#include <catch2/catch_test_macros.hpp>

using namespace TestAudio;

namespace
{
    std::unique_ptr<ChrysalisProcessor> shifter (float semitones, float spreadCents = 0.0f)
    {
        auto p = makeProcessor();
        set (*p, "pitch_on", 1.0f);
        set (*p, "pitch_mix", 100.0f);
        set (*p, "pitch_semitones", semitones);
        set (*p, "pitch_spread", spreadCents);
        set (*p, "pitch_tone", 20000.0f);
        set (*p, "pitch_window", 60.0f);
        return p;
    }

    // Fréquence dominante par comptage des passages à zéro montants, sur un canal, après 0,3 s ; et niveau RMS (dB).
    std::pair<double, double> measure (ChrysalisProcessor& p, double frequency, int channel, double seconds = 2.0)
    {
        juce::AudioBuffer<float> buffer (2, defaultBlock);
        juce::MidiBuffer midi;
        double phase = 0.0, energy = 0.0;
        int crossings = 0, counted = 0;
        float previous = 0.0f;

        for (int b = 0; b < blocksFor (seconds + 0.3); ++b)
        {
            for (int i = 0; i < defaultBlock; ++i)
            {
                const auto v = 0.4f * (float) std::sin (juce::MathConstants<double>::twoPi * phase);
                phase += frequency / defaultRate;
                buffer.setSample (0, i, v);
                buffer.setSample (1, i, v);
            }

            p.processBlock (buffer, midi);

            if (b < blocksFor (0.3))
                continue;

            for (int i = 0; i < defaultBlock; ++i)
            {
                const auto x = buffer.getSample (channel, i);
                crossings += (previous < 0.0f && x >= 0.0f) ? 1 : 0;
                previous = x;
                energy += (double) x * x;
                ++counted;
            }
        }

        const auto rms = 10.0 * std::log10 (energy / counted / (0.4 * 0.4 * 0.5) + 1.0e-30);
        return { crossings / ((double) counted / defaultRate), rms };
    }
}

TEST_CASE ("Pitch Shift : octave haute, quinte, octave basse (fréquence mesurée)", "[pitch]")
{
    for (const auto [semitones, expected] : { std::pair { 12.0f, 880.0 }, std::pair { 7.0f, 659.26 }, std::pair { -12.0f, 220.0 },
                                              std::pair { 0.0f, 440.0 } })
    {
        auto p = shifter (semitones);
        const auto [frequency, level] = measure (*p, 440.0, 0);
        INFO (semitones << " demi-tons : " << frequency << " Hz (attendu " << expected << "), niveau " << level << " dB");
        CHECK (std::abs (frequency - expected) / expected < 0.02);  // le comptage des passages à zéro est un peu dérangé par les fondus des têtes
        CHECK (std::abs (level) < 2.5);
    }
}

TEST_CASE ("Pitch Shift : Spread écarte gauche (plus bas) et droite (plus haut)", "[pitch]")
{
    auto p = shifter (0.0f, 25.0f);
    set (*p, "pitch_macro", 100.0f);  // Spread x 2 : 50 cents, ± 25 de chaque côté (borné à 25 au total)
    const auto left = measure (*p, 1000.0, 0, 3.0).first;
    auto q = shifter (0.0f, 25.0f);
    set (*q, "pitch_macro", 100.0f);
    const auto right = measure (*q, 1000.0, 1, 3.0).first;
    INFO ("gauche " << left << " Hz, droite " << right << " Hz");
    CHECK (left < 1000.0);
    CHECK (right > 1000.0);
    CHECK (std::abs (1200.0 * std::log2 (right / left) - 25.0) < 4.0);
}

TEST_CASE ("Pitch Shift : changer d'intervalle ne fait pas de clic", "[pitch][clicks]")
{
    bool finite = true;
    const auto ratio = transitionRatio ([] (ChrysalisProcessor& p) { set (p, "pitch_on", 1.0f); set (p, "pitch_semitones", 12.0f); },
                                        [] (ChrysalisProcessor& p) { set (p, "pitch_semitones", 7.0f); }, finite);
    INFO ("rapport de courbure " << ratio);
    CHECK (finite);
    CHECK (ratio < clickThreshold);
}

TEST_CASE ("Pitch Shift v0.11 : moteur Spectral, latence annoncée seulement quand il sert, hauteur juste, sec exact", "[pitch][spectral]")
{
    auto spectral = [] (int mode, float mix)
    {
        auto p = makeProcessor();
        const auto base = p->getLatencySamples();
        set (*p, "pitch_on", 1.0f);
        p->selectMode (p->getRack().indexOf ("pitch"), mode);
        set (*p, "pitch_mix", mix);
        set (*p, "pitch_spread", 0.0f);
        set (*p, "pitch_tone", 20000.0f);
        p->applyPendingPrepare();
        CHECK (p->getLatencySamples() == base);  // Tape : rien ne change

        set (*p, "pitch_engine", 1.0f);
        p->applyPendingPrepare();
        CHECK (p->getLatencySamples() > base);
        CHECK (p->getLatencySamples() < base + (int) (0.2 * defaultRate));
        return p;
    };

    // Sinus traité pendant 3 s : sortie gauche.
    auto run = [] (ChrysalisProcessor& p, double hz)
    {
        std::vector<float> out;
        juce::AudioBuffer<float> buffer (2, defaultBlock);
        juce::MidiBuffer midi;

        for (int b = 0, n = 0; b < blocksFor (3.0); ++b)
        {
            for (int i = 0; i < defaultBlock; ++i, ++n)
            {
                const auto x = 0.4f * (float) std::sin (juce::MathConstants<double>::twoPi * hz * n / defaultRate);
                buffer.setSample (0, i, x);
                buffer.setSample (1, i, x);
            }

            p.processBlock (buffer, midi);
            out.insert (out.end(), buffer.getReadPointer (0), buffer.getReadPointer (0) + defaultBlock);
        }

        return out;
    };

    for (const auto& [mode, ratio] : { std::pair { 0, 2.0 }, std::pair { 1, 0.5 }, std::pair { 2, std::pow (2.0, 7.0 / 12.0) } })
    {
        auto p = spectral (mode, 100.0f);
        const auto out = run (*p, 330.0);
        int crossings = 0;
        const auto from = (size_t) defaultRate;

        for (size_t i = from; i < out.size(); ++i)
            crossings += out[i - 1] < 0.0f && out[i] >= 0.0f ? 1 : 0;

        const auto hz = crossings / ((double) (out.size() - from) / defaultRate);
        INFO ("mode " << mode << " : " << hz << " Hz");
        CHECK (std::abs (hz / (330.0 * ratio) - 1.0) < 0.02);
    }

    // Mix 0 % : le sec, retardé exactement de la latence annoncée.
    {
        auto p = spectral (0, 0.0f);
        const auto out = run (*p, 330.0);
        const auto latency = p->getLatencySamples();
        float difference = 0.0f;

        for (size_t i = (size_t) defaultRate; i < out.size(); ++i)
            difference = juce::jmax (difference, std::abs (out[i] - 0.4f * (float) std::sin (juce::MathConstants<double>::twoPi * 330.0 * (double) ((int) i - latency) / defaultRate)));

        CHECK (difference < 1.0e-5f);

        // Un projet rouvert avec Spectral retrouve sa latence.
        juce::MemoryBlock state;
        p->getStateInformation (state);
        auto reopened = makeProcessor();
        reopened->setStateInformation (state.getData(), (int) state.getSize());
        reopened->applyPendingPrepare();
        CHECK (reopened->getLatencySamples() == latency);

        set (*p, "pitch_engine", 0.0f);
        p->applyPendingPrepare();
        CHECK (p->getLatencySamples() == makeProcessor()->getLatencySamples());
    }
}
