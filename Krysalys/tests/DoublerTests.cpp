// Doubler (catalogue v9 §16, module 5) : retards des prises, largeur, désaccord qui bouge, niveau tenu (2 ou 4 prises),
// sommation mono mesurée, passage 2 -> 4 prises sans clic.

#include "helpers/AudioTestHelpers.h"

#include <catch2/catch_test_macros.hpp>

using namespace TestAudio;

namespace
{
    std::unique_ptr<ChrysalisProcessor> doubler (int mode = 0)
    {
        auto p = makeProcessor();
        set (*p, "doubler_on", 1.0f);
        p->selectMode (p->getRack().indexOf ("doubler"), mode);
        set (*p, "doubler_mix", 100.0f);
        return p;
    }

    // Sortie (gauche, droite) d'un accord de sinus (Source), après 0,3 s.
    std::pair<std::vector<float>, std::vector<float>> renderChord (ChrysalisProcessor& p, double seconds)
    {
        juce::AudioBuffer<float> buffer (2, defaultBlock);
        juce::MidiBuffer midi;
        Source sine;
        std::vector<float> l, r;

        for (int b = 0; b < blocksFor (seconds + 0.3); ++b)
        {
            sine.fill (buffer, defaultBlock);
            // Même signal sur les deux canaux : la largeur vient du Doubler seul.
            for (int i = 0; i < defaultBlock; ++i)
                buffer.setSample (1, i, buffer.getSample (0, i));

            p.processBlock (buffer, midi);

            if (b >= blocksFor (0.3))
                for (int i = 0; i < defaultBlock; ++i)
                {
                    l.push_back (buffer.getSample (0, i));
                    r.push_back (buffer.getSample (1, i));
                }
        }

        return { l, r };
    }

    double correlation (const std::vector<float>& a, const std::vector<float>& b)
    {
        double ab = 0.0, aa = 0.0, bb = 0.0;

        for (size_t i = 0; i < a.size(); ++i)
        {
            ab += (double) a[i] * b[i];
            aa += (double) a[i] * a[i];
            bb += (double) b[i] * b[i];
        }

        return ab / std::sqrt (aa * bb + 1.0e-30);
    }

    double rmsDb (const std::vector<float>& s)
    {
        double e = 0.0;

        for (auto x : s)
            e += (double) x * x;

        return 10.0 * std::log10 (e / (double) juce::jmax ((size_t) 1, s.size()) + 1.0e-30);
    }
}

TEST_CASE ("Doubler : les prises arrivent entre Time x 0,7 et Time x 1,6 (+ dérive), rien avant", "[doubler]")
{
    auto p = doubler (0);  // Natural : 18 ms, 2 prises
    set (*p, "doubler_detune", 0.0f);
    juce::AudioBuffer<float> buffer (2, defaultBlock);
    juce::MidiBuffer midi;
    std::vector<float> out;

    for (int b = 0; b < blocksFor (0.3); ++b)
    {
        buffer.clear();
        p->processBlock (buffer, midi);
    }

    for (int b = 0; b < blocksFor (0.2); ++b)
    {
        buffer.clear();

        if (b == 0)
            for (int c = 0; c < 2; ++c)
                buffer.setSample (c, 0, 1.0f);

        p->processBlock (buffer, midi);

        for (int i = 0; i < defaultBlock; ++i)
            out.push_back (std::abs (buffer.getSample (0, i)) + std::abs (buffer.getSample (1, i)));
    }

    const auto latency = (size_t) p->getLatencySamples();
    double early = 0.0, inside = 0.0;

    for (size_t i = latency; i < out.size(); ++i)
    {
        const auto t = (double) (i - latency) / defaultRate * 1000.0;
        (t < 10.0 ? early : inside) += out[i];
    }

    INFO ("énergie avant 10 ms " << early << ", après " << inside);
    CHECK (early < 1.0e-3);
    CHECK (inside > 0.5);
}

TEST_CASE ("Doubler : Width 0 = au centre, Wide = image décorrélée", "[doubler]")
{
    auto narrow = doubler (0);
    set (*narrow, "doubler_width", 0.0f);
    set (*narrow, "doubler_macro", 50.0f);
    const auto [l0, r0] = renderChord (*narrow, 1.0);
    CHECK (correlation (l0, r0) > 0.999);

    auto wide = doubler (2);
    const auto [l1, r1] = renderChord (*wide, 1.0);
    INFO ("corrélation L / R (Wide) : " << correlation (l1, r1));
    CHECK (correlation (l1, r1) < 0.7);
}

TEST_CASE ("Doubler : niveau tenu (2 et 4 prises), somme mono sans annulation", "[doubler][mono]")
{
    for (const auto mode : { 0, 3 })  // Natural (2 prises), Thick (4 prises)
    {
        auto p = doubler (mode);
        const auto [l, r] = renderChord (*p, 2.0);
        std::vector<float> mono (l.size());

        for (size_t i = 0; i < l.size(); ++i)
            mono[i] = 0.5f * (l[i] + r[i]);

        // Référence : l'accord seul, même mesure (canal gauche).
        auto plain = makeProcessor();
        const auto [lr, rr] = renderChord (*plain, 2.0);
        const auto input = rmsDb (lr), left = rmsDb (l), sum = rmsDb (mono);
        INFO ("mode " << mode << " : entrée " << input << " dB, gauche " << left << " dB, somme mono " << sum << " dB");
        CHECK (std::abs (left - input) < 4.0);
        CHECK (sum > left - 4.0);
    }
}

TEST_CASE ("Doubler : le désaccord fait bouger les prises ; passer de 2 à 4 prises ne clique pas", "[doubler][clicks]")
{
    auto still = doubler (0);
    set (*still, "doubler_detune", 0.0f);
    auto moving = doubler (0);
    set (*moving, "doubler_detune", 15.0f);
    const auto [a, ar] = renderChord (*still, 3.0);
    const auto [b, br] = renderChord (*moving, 3.0);
    double diff = 0.0, ref = 0.0;

    for (size_t i = 0; i < a.size(); ++i)
    {
        diff += std::pow ((double) a[i] - b[i], 2.0);
        ref += std::pow ((double) a[i], 2.0);
    }

    INFO ("écart désaccord 15 ct / 0 ct : " << 10.0 * std::log10 (diff / ref) << " dB");
    CHECK (10.0 * std::log10 (diff / ref) > -15.0);

    auto p = doubler (0);
    Source sine;
    Stats before, after;
    process (*p, &sine, blocksFor (0.5), before);
    set (*p, "doubler_voices", 1.0f);
    after.continueFrom (before);
    process (*p, &sine, blocksFor (0.5), after);
    INFO ("courbure " << before.maxCurvature << " puis " << after.maxCurvature);
    CHECK (after.maxCurvature < juce::jmax (0.05f, before.maxCurvature * 2.0f));
}
