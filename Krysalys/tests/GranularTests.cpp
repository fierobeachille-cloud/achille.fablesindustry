// Granular (catalogue v9 §16, module 15) : les grains rejouent le passé puis s'éteignent, densité respectée, Pitch
// transpose, Freeze fige l'instant, stable avec Chaos à fond.

#include "helpers/AudioTestHelpers.h"

#include <catch2/catch_test_macros.hpp>

using namespace TestAudio;

namespace
{
    std::unique_ptr<ChrysalisProcessor> granular (int mode)
    {
        auto p = makeProcessor();
        set (*p, "granular_on", 1.0f);
        p->selectMode (p->getRack().indexOf ("granular"), mode);
        set (*p, "granular_mix", 100.0f);
        return p;
    }

    void calm (ChrysalisProcessor& p)
    {
        set (p, "granular_pitchspray", 0.0f);
        set (p, "granular_octave", 0.0f);
        set (p, "granular_reverse", 0.0f);
        set (p, "granular_macro", 50.0f);
    }

    // Sortie gauche pour une sinusoïde (fréquence), après 0,5 s ; fréquence par passages à zéro montants.
    double zeroCrossingHz (ChrysalisProcessor& p, double frequency, double seconds)
    {
        juce::AudioBuffer<float> buffer (2, defaultBlock);
        juce::MidiBuffer midi;
        double phase = 0.0;
        int crossings = 0, counted = 0;
        float previous = 0.0f;

        for (int b = 0; b < blocksFor (seconds + 0.5); ++b)
        {
            for (int i = 0; i < defaultBlock; ++i)
            {
                const auto v = 0.4f * (float) std::sin (juce::MathConstants<double>::twoPi * phase);
                phase += frequency / defaultRate;
                buffer.setSample (0, i, v);
                buffer.setSample (1, i, v);
            }

            p.processBlock (buffer, midi);

            if (b < blocksFor (0.5))
                continue;

            for (int i = 0; i < defaultBlock; ++i)
            {
                const auto x = buffer.getSample (0, i) + buffer.getSample (1, i);
                crossings += (previous < 0.0f && x >= 0.0f) ? 1 : 0;
                previous = x;
                ++counted;
            }
        }

        return crossings / ((double) counted / defaultRate);
    }
}

TEST_CASE ("Granular : après la musique, les grains rejouent le passé puis tout s'éteint", "[granular]")
{
    for (int mode = 0; mode < 5; ++mode)
    {
        auto p = granular (mode);
        Source saw;
        saw.saw = true;
        Stats playing, after, end;
        process (*p, &saw, blocksFor (1.0), playing);
        process (*p, nullptr, blocksFor (0.3), after);
        process (*p, nullptr, blocksFor (p->getTailLengthSeconds()), end);
        Stats last;
        process (*p, nullptr, blocksFor (0.3), last);

        INFO ("mode " << mode << " : crête en jouant " << playing.peak << ", juste après " << after.peak << ", à la fin " << last.peak);
        CHECK (playing.finite);
        CHECK (playing.peak < 2.0f);
        CHECK (after.peak > 0.01f);   // le passé ressort encore
        CHECK (last.peak < 1.0e-4f);  // puis le silence
    }
}

TEST_CASE ("Granular : Pitch +12 transpose d'une octave, 0 garde la hauteur", "[granular]")
{
    for (const auto [semitones, expected] : { std::pair { 0.0f, 300.0 }, std::pair { 12.0f, 600.0 } })
    {
        auto p = granular (0);
        calm (*p);
        set (*p, "granular_pitch", semitones);
        set (*p, "granular_size", 200.0f);
        set (*p, "granular_density", 20.0f);
        const auto hz = zeroCrossingHz (*p, 300.0, 3.0);
        INFO (semitones << " demi-tons : " << hz << " Hz (attendu " << expected << ")");
        CHECK (std::abs (hz - expected) / expected < 0.05);
    }
}

TEST_CASE ("Granular : Freeze garde l'instant figé, même si l'entrée change", "[granular]")
{
    auto p = granular (0);
    calm (*p);
    set (*p, "granular_size", 200.0f);
    set (*p, "granular_density", 20.0f);
    zeroCrossingHz (*p, 300.0, 2.0);  // on capture 300 Hz
    set (*p, "granular_freeze", 1.0f);
    const auto frozen = zeroCrossingHz (*p, 900.0, 3.0);  // l'entrée passe à 900 Hz
    INFO ("figé : " << frozen << " Hz");
    CHECK (std::abs (frozen - 300.0) / 300.0 < 0.08);

    set (*p, "granular_freeze", 0.0f);
    const auto free = zeroCrossingHz (*p, 900.0, 3.0);
    INFO ("libre : " << free << " Hz");
    CHECK (std::abs (free - 900.0) / 900.0 < 0.08);
}

TEST_CASE ("Granular : Chaos à fond, toutes les textures restent stables et au bon niveau", "[granular]")
{
    for (int mode = 0; mode < 5; ++mode)
    {
        auto p = granular (mode);
        set (*p, "granular_macro", 100.0f);
        Source saw;
        saw.saw = true;
        Stats warm, s;
        process (*p, &saw, blocksFor (1.0), warm);
        process (*p, &saw, blocksFor (3.0), s);
        INFO ("mode " << mode << " : " << s.gainDb() << " dB, crête " << s.peak);
        CHECK (s.finite);
        CHECK (s.peak < 2.0f);
        CHECK (std::abs (s.gainDb()) < 9.0);
    }
}
