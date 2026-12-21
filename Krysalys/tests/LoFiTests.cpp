// Lo-Fi / Worn (catalogue v9 §16, module 13) : silence = silence (souffle qui suit l'entrée), Age qui resserre la bande,
// souffle et craquements présents pendant la musique, trous de niveau, wow qui fait bouger la hauteur, niveau tenu.

#include "helpers/AudioTestHelpers.h"
#include "dsp/core/Svf.h"

#include <catch2/catch_test_macros.hpp>

using namespace TestAudio;

namespace
{
    std::unique_ptr<ChrysalisProcessor> lofi (int mode)
    {
        auto p = makeProcessor();
        set (*p, "lofi_on", 1.0f);
        p->selectMode (p->getRack().indexOf ("lofi"), mode);
        return p;
    }

    void clean (ChrysalisProcessor& p)
    {
        for (auto id : { "lofi_wow", "lofi_flutter", "lofi_age", "lofi_drive", "lofi_noise", "lofi_crackle", "lofi_dropout" })
            set (p, id, 0.0f);

        set (p, "lofi_macro", 50.0f);
    }

    // Sortie gauche pour une sinusoïde (amplitude, fréquence), après 0,3 s.
    std::vector<float> sineOut (ChrysalisProcessor& p, double frequency, float amplitude, double seconds)
    {
        juce::AudioBuffer<float> buffer (2, defaultBlock);
        juce::MidiBuffer midi;
        std::vector<float> out;
        double phase = 0.0;

        for (int b = 0; b < blocksFor (seconds + 0.3); ++b)
        {
            for (int i = 0; i < defaultBlock; ++i)
            {
                const auto v = amplitude * (float) std::sin (juce::MathConstants<double>::twoPi * phase);
                phase += frequency / defaultRate;
                buffer.setSample (0, i, v);
                buffer.setSample (1, i, v);
            }

            p.processBlock (buffer, midi);

            if (b >= blocksFor (0.3))
                for (int i = 0; i < defaultBlock; ++i)
                    out.push_back (buffer.getSample (0, i));
        }

        return out;
    }

    double rmsDb (const std::vector<float>& s)
    {
        double e = 0.0;

        for (auto x : s)
            e += (double) x * x;

        return 10.0 * std::log10 (e / (double) juce::jmax ((size_t) 1, s.size()) + 1.0e-30);
    }

    // Au-dessus de 6 kHz (passe-haut 12 dB/oct) : énergie (dB), ou crête (dB) pour les craquements, brefs.
    double highBandDb (const std::vector<float>& s, bool peak = false)
    {
        Svf filter;
        const auto coeffs = Svf::coeffs (6000.0f, defaultRate);
        std::vector<float> high;
        float top = 0.0f;

        for (size_t i = 0; i < s.size(); ++i)
        {
            high.push_back (filter.highPass (s[i], coeffs));

            if (i > 2400)  // après le démarrage du filtre de mesure
                top = juce::jmax (top, std::abs (high.back()));
        }

        return peak ? 20.0 * std::log10 (top + 1.0e-20) : rmsDb (high);
    }
}

TEST_CASE ("Lo-Fi : silence = silence, et plus de souffle 2 s après la musique", "[lofi]")
{
    for (int mode = 0; mode < 5; ++mode)
    {
        auto p = lofi (mode);
        Stats quiet;
        process (*p, nullptr, blocksFor (1.0), quiet);
        INFO ("mode " << mode);
        CHECK (quiet.peak == 0.0f);

        Source saw;
        saw.saw = true;
        Stats playing, tail, end;
        process (*p, &saw, blocksFor (1.0), playing);
        process (*p, nullptr, blocksFor (p->getTailLengthSeconds()), tail);
        process (*p, nullptr, blocksFor (0.5), end);
        CHECK (playing.finite);
        CHECK (end.peak < 1.0e-4f);
    }
}

TEST_CASE ("Lo-Fi : Age resserre la bande (10 kHz très atténué, 1 kHz gardé)", "[lofi]")
{
    auto p = lofi (0);
    clean (*p);
    set (*p, "lofi_age", 100.0f);
    const auto high = rmsDb (sineOut (*p, 10000.0, 0.3f, 0.5)) - rmsDb (std::vector<float> (100, 0.3f / std::sqrt (2.0f)));
    auto q = lofi (0);
    clean (*q);
    set (*q, "lofi_age", 100.0f);
    const auto mid = rmsDb (sineOut (*q, 1000.0, 0.3f, 0.5)) - rmsDb (std::vector<float> (100, 0.3f / std::sqrt (2.0f)));
    INFO ("10 kHz : " << high << " dB, 1 kHz : " << mid << " dB");
    CHECK (high < -20.0);
    CHECK (mid > -3.0);
}

TEST_CASE ("Lo-Fi : souffle et craquements pendant la musique, rien sans eux", "[lofi]")
{
    auto measure = [] (const char* id, bool peak)
    {
        auto p = lofi (0);
        clean (*p);

        if (id != nullptr)
            set (*p, id, 100.0f);

        return highBandDb (sineOut (*p, 200.0, 0.4f, 2.0), peak);
    };

    const auto none = measure (nullptr, false), hiss = measure ("lofi_noise", false);
    const auto nonePeak = measure (nullptr, true), cracklePeak = measure ("lofi_crackle", true);
    INFO ("au-dessus de 6 kHz : énergie sans " << none << " dB, avec souffle " << hiss << " dB ; crête sans " << nonePeak
                                                << " dB, avec craquements " << cracklePeak << " dB");
    CHECK (hiss > none + 10.0);
    CHECK (cracklePeak > nonePeak + 20.0);
}

TEST_CASE ("Lo-Fi : Dropouts creusent le niveau par moments ; Wow fait bouger la hauteur", "[lofi]")
{
    auto p = lofi (0);
    clean (*p);
    set (*p, "lofi_dropout", 100.0f);
    const auto out = sineOut (*p, 500.0, 0.5f, 8.0);
    auto lowest = 10.0f;

    // Enveloppe par fenêtres de 10 ms : au moins une fenêtre nettement plus faible.
    for (size_t start = 0; start + 480 < out.size(); start += 480)
    {
        float peak = 0.0f;

        for (size_t i = start; i < start + 480; ++i)
            peak = juce::jmax (peak, std::abs (out[i]));

        lowest = juce::jmin (lowest, peak);
    }

    INFO ("crête la plus basse sur 10 ms : " << lowest);
    CHECK (lowest < 0.3f);

    auto still = lofi (0);
    clean (*still);
    auto moving = lofi (0);
    clean (*moving);
    set (*moving, "lofi_wow", 100.0f);
    const auto a = sineOut (*still, 440.0, 0.3f, 2.0), b = sineOut (*moving, 440.0, 0.3f, 2.0);
    double diff = 0.0, ref = 0.0;

    for (size_t i = 0; i < a.size(); ++i)
    {
        diff += std::pow ((double) a[i] - b[i], 2.0);
        ref += std::pow ((double) a[i], 2.0);
    }

    INFO ("écart wow / sans wow : " << 10.0 * std::log10 (diff / ref) << " dB");
    CHECK (10.0 * std::log10 (diff / ref) > -10.0);
}

TEST_CASE ("Lo-Fi : niveau tenu dans tous les modes", "[lofi]")
{
    for (int mode = 0; mode < 5; ++mode)
    {
        auto p = lofi (mode);
        Source saw;
        saw.saw = true;
        Stats warm, s;
        process (*p, &saw, blocksFor (0.5), warm);
        process (*p, &saw, blocksFor (2.0), s);
        INFO ("mode " << mode << " : " << s.gainDb() << " dB, crête " << s.peak);
        CHECK (std::abs (s.gainDb()) < 6.0);
        CHECK (s.peak < 1.5f);
    }
}
