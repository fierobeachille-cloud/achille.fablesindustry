// Bitcrusher (catalogue v9 §16, module 11) : quantification (nombre de niveaux), cadence réduite (marches de la bonne
// longueur), silence = silence, niveau tenu, Jitter, macro Crush, pas d'emballement.

#include "helpers/AudioTestHelpers.h"
#include "dsp/modules/Bitcrusher.h"

#include <catch2/catch_test_macros.hpp>

#include <set>

using namespace TestAudio;

namespace
{
    std::unique_ptr<ChrysalisProcessor> crusher (int mode)
    {
        auto p = makeProcessor();
        set (*p, "bitcrusher_on", 1.0f);
        p->selectMode (p->getRack().indexOf ("bitcrusher"), mode);
        set (*p, "bitcrusher_mix", 100.0f);
        set (*p, "bitcrusher_tone", 20000.0f);
        set (*p, "bitcrusher_drive", 0.0f);
        set (*p, "bitcrusher_jitter", 0.0f);
        return p;
    }

    // Sortie gauche d'une rampe lente (-0,9 à 0,9) : on y lit les marches.
    std::vector<float> rampOut (ChrysalisProcessor& p, double seconds)
    {
        juce::AudioBuffer<float> buffer (2, defaultBlock);
        juce::MidiBuffer midi;
        std::vector<float> out;
        const auto total = (int) (seconds * defaultRate);
        int n = 0;

        for (int b = 0; b < blocksFor (seconds); ++b)
        {
            for (int i = 0; i < defaultBlock; ++i, ++n)
            {
                const auto v = -0.9f + 1.8f * (float) n / (float) total;
                buffer.setSample (0, i, v);
                buffer.setSample (1, i, v);
            }

            p.processBlock (buffer, midi);

            for (int i = 0; i < defaultBlock; ++i)
                out.push_back (buffer.getSample (0, i));
        }

        out.erase (out.begin(), out.begin() + (std::ptrdiff_t) p.getLatencySamples());
        return out;
    }
}

TEST_CASE ("Bitcrusher : quantification (niveaux, zéro conservé, 16 bits transparent)", "[bitcrusher]")
{
    std::set<float> levels;

    for (float x = -1.0f; x <= 1.0f; x += 0.001f)
        levels.insert (Bitcrusher::quantize (x, 3.0f));

    CHECK (levels.size() <= 9);  // 3 bits : 2^3 marches (+ la borne)
    CHECK (Bitcrusher::quantize (0.0f, 2.0f) == 0.0f);
    CHECK (Bitcrusher::quantize (0.3141f, 16.0f) == 0.3141f);
    CHECK (std::abs (Bitcrusher::quantize (0.3141f, 12.0f) - 0.3141f) < 2.0f / 4096.0f);
}

TEST_CASE ("Bitcrusher : sur une rampe, marches de 2 / 2^bits en hauteur et de fs / Rate en durée", "[bitcrusher]")
{
    auto p = crusher (2);  // Console : 5 bits, 11 025 Hz
    set (*p, "bitcrusher_macro", 50.0f);
    const auto out = rampOut (*p, 1.0);

    std::set<float> values;
    int changes = 0;

    for (size_t i = 4000; i < out.size() - 1000; ++i)  // après le fondu d'entrée de l'effet (60 ms)
    {
        values.insert (out[i]);
        changes += out[i] != out[i - 1] ? 1 : 0;
    }

    // 5 bits sur la plage -0,9..0,9 : environ 29 marches de 2/32 ; la valeur ne change jamais plus vite que la cadence.
    juce::String sample;

    for (size_t i = 20000; i < 20040; ++i)
        sample << out[i] << " ";

    INFO ("valeurs distinctes " << values.size() << ", changements " << changes << " ; " << sample);
    CHECK (values.size() <= 31);
    CHECK (values.size() >= 25);
    CHECK (changes <= 32);
}

TEST_CASE ("Bitcrusher : silence = silence ; niveau tenu ; macro Crush plus dure à droite", "[bitcrusher]")
{
    for (int mode = 0; mode < 5; ++mode)
    {
        auto p = crusher (mode);
        Stats s;
        process (*p, nullptr, blocksFor (0.5), s);
        INFO ("mode " << mode);
        CHECK (s.peak == 0.0f);

        Source sine;
        Stats level;
        auto q = crusher (mode);
        process (*q, &sine, blocksFor (1.0), level);
        CHECK (level.finite);
        CHECK (std::abs (level.gainDb()) < 4.0);
    }

    // Erreur (sortie - entrée) plus forte avec Crush à droite qu'à gauche.
    auto errorDb = [] (float macro)
    {
        auto p = crusher (1);  // 8-Bit
        set (*p, "bitcrusher_macro", macro);
        const auto out = rampOut (*p, 0.5);
        double e = 0.0;
        const auto total = (int) (0.5 * defaultRate);

        for (size_t i = 1000; i < out.size(); ++i)
        {
            const auto in = -0.9f + 1.8f * (float) (i + (size_t) 0) / (float) total;
            e += std::pow ((double) out[i] - in, 2.0);
        }

        return 10.0 * std::log10 (e / (double) out.size());
    };

    const auto soft = errorDb (0.0f), hard = errorDb (100.0f);
    INFO ("erreur Crush 0 % " << soft << " dB, 100 % " << hard << " dB");
    CHECK (hard > soft + 20.0);
}

TEST_CASE ("Bitcrusher : Jitter rend la cadence irrégulière, sans emballement", "[bitcrusher]")
{
    auto steady = crusher (3);
    set (*steady, "bitcrusher_jitter", 0.0f);
    auto shaky = crusher (3);
    set (*shaky, "bitcrusher_jitter", 100.0f);

    auto runLengths = [] (const std::vector<float>& s)
    {
        std::set<int> lengths;
        int run = 1;

        for (size_t i = 4000; i < s.size(); ++i)
        {
            if (s[i] == s[i - 1])
                ++run;
            else
            {
                lengths.insert (run);
                run = 1;
            }
        }

        return lengths.size();
    };

    Source saw;
    saw.saw = true;
    Stats a, b;
    process (*steady, &saw, blocksFor (0.5), a);
    process (*shaky, &saw, blocksFor (0.5), b);
    CHECK (b.finite);
    CHECK (b.peak < 2.0f);

    // Cadence lue sur une sinusoïde rapide en 16 bits : chaque maintien donne une nouvelle valeur.
    auto holdLengths = [&runLengths] (float jitterPercent)
    {
        auto p = crusher (3);
        set (*p, "bitcrusher_bits", 16.0f);
        set (*p, "bitcrusher_macro", 50.0f);
        set (*p, "bitcrusher_jitter", jitterPercent);
        juce::AudioBuffer<float> buffer (2, defaultBlock);
        juce::MidiBuffer midi;
        std::vector<float> out;
        double phase = 0.0;

        for (int b = 0; b < blocksFor (0.5); ++b)
        {
            for (int i = 0; i < defaultBlock; ++i)
            {
                const auto v = 0.5f * (float) std::sin (juce::MathConstants<double>::twoPi * phase);
                phase += 1234.0 / defaultRate;
                buffer.setSample (0, i, v);
                buffer.setSample (1, i, v);
            }

            p->processBlock (buffer, midi);

            for (int i = 0; i < defaultBlock; ++i)
                out.push_back (buffer.getSample (0, i));
        }

        return runLengths (out);
    };

    const auto regular = holdLengths (0.0f), irregular = holdLengths (100.0f);
    INFO ("longueurs de maintien distinctes : " << regular << " sans Jitter, " << irregular << " avec");
    CHECK (irregular > regular + 3);
}
