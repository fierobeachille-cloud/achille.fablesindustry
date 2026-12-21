// Reverb (catalogue v9 §16, module 8) : durée mesurée (RT60), macro Size, stabilité aux extrêmes (Shimmer compris),
// Freeze, niveau, sommation mono, changements sans clic, silence après la queue pour chaque mode.

#include "helpers/AudioTestHelpers.h"
#include "dsp/modules/Reverb.h"

#include <catch2/catch_test_macros.hpp>

using namespace TestAudio;

namespace
{
    // Reverb seule, Mix 100 %, sans premières réflexions ni modulation ni filtres : la queue pure.
    std::unique_ptr<ChrysalisProcessor> cleanReverb (float decaySeconds)
    {
        auto p = makeProcessor();
        set (*p, "reverb_on", 1.0f);
        set (*p, "reverb_mix", 100.0f);
        set (*p, "reverb_decay", decaySeconds);
        set (*p, "reverb_predelay", 0.0f);
        set (*p, "reverb_early", 0.0f);
        set (*p, "reverb_modulation", 0.0f);
        set (*p, "reverb_shimmer", 0.0f);
        set (*p, "reverb_lowcut", 20.0f);
        set (*p, "reverb_highcut", 20000.0f);
        return p;
    }

    // Énergie (L + R) échantillon par échantillon de la réponse à une impulsion.
    std::vector<double> impulseEnergy (ChrysalisProcessor& p, double seconds)
    {
        juce::AudioBuffer<float> buffer (2, defaultBlock);
        juce::MidiBuffer midi;

        for (int b = 0; b < blocksFor (0.3); ++b)
        {
            buffer.clear();
            p.processBlock (buffer, midi);
        }

        std::vector<double> energy;

        for (int b = 0; b < blocksFor (seconds); ++b)
        {
            buffer.clear();

            if (b == 0)
            {
                buffer.setSample (0, 0, 1.0f);
                buffer.setSample (1, 0, 1.0f);
            }

            p.processBlock (buffer, midi);

            for (int i = 0; i < defaultBlock; ++i)
                energy.push_back ((double) buffer.getSample (0, i) * buffer.getSample (0, i)
                                  + (double) buffer.getSample (1, i) * buffer.getSample (1, i));
        }

        return energy;
    }

    // RT60 par intégration inverse de Schroeder : pente entre -5 et -25 dB, prolongée à -60 dB.
    double measuredRt60 (const std::vector<double>& energy)
    {
        std::vector<double> remaining (energy.size());
        double sum = 0.0;

        for (size_t i = energy.size(); i-- > 0;)
            remaining[i] = (sum += energy[i]);

        const auto total = remaining.front();
        double t5 = -1.0, t25 = -1.0;

        for (size_t i = 0; i < remaining.size(); ++i)
        {
            const auto db = 10.0 * std::log10 (remaining[i] / total + 1.0e-30);

            if (t5 < 0.0 && db <= -5.0)
                t5 = (double) i / defaultRate;

            if (t25 < 0.0 && db <= -25.0)
            {
                t25 = (double) i / defaultRate;
                break;
            }
        }

        return t25 > t5 && t5 >= 0.0 ? (t25 - t5) * 3.0 : -1.0;
    }

    // Niveau RMS (dB) d'un bloc de mesures.
    double rmsDb (const Stats& s, double seconds) { return 10.0 * std::log10 (s.outSquares / (seconds * defaultRate * 2.0) + 1.0e-30); }
}

TEST_CASE ("Reverb : la durée mesurée suit Decay (RT60)", "[reverb]")
{
    for (const auto decay : { 0.6f, 1.5f, 4.0f })
    {
        auto p = cleanReverb (decay);
        const auto rt = measuredRt60 (impulseEnergy (*p, decay * 1.5 + 0.5));
        INFO ("Decay " << decay << " s : RT60 mesuré " << rt << " s");
        CHECK (rt > decay * 0.75);
        CHECK (rt < decay * 1.25);
    }
}

TEST_CASE ("Reverb : macro Size, plus grande et plus longue", "[reverb]")
{
    double rt[2] {};

    for (int i = 0; i < 2; ++i)
    {
        auto p = cleanReverb (1.5f);
        set (*p, "reverb_macro", i == 0 ? 0.0f : 100.0f);
        rt[i] = measuredRt60 (impulseEnergy (*p, 6.0));
    }

    INFO ("Size 0 % : " << rt[0] << " s, Size 100 % : " << rt[1] << " s");
    CHECK (rt[0] > 0.3);
    CHECK (rt[1] > rt[0] * 4.0);  // x 0,35 contre x 2,8 : rapport 8 attendu
}

TEST_CASE ("Reverb : stable aux extrêmes (tous les modes, Shimmer et Decay à fond)", "[reverb]")
{
    for (int mode = 0; mode < 9; ++mode)
        for (const auto diffusion : { 0.0f, 100.0f })
        {
            auto p = makeProcessor();
            set (*p, "reverb_on", 1.0f);
            p->selectMode (p->getRack().indexOf ("reverb"), mode);
            set (*p, "reverb_decay", 20.0f);
            set (*p, "reverb_macro", 100.0f);
            set (*p, "reverb_shimmer", 100.0f);
            set (*p, "reverb_modulation", 100.0f);
            set (*p, "reverb_diffusion", diffusion);
            set (*p, "reverb_mix", 100.0f);

            Source saw;
            saw.saw = true;
            Stats playing, after, late;
            process (*p, &saw, blocksFor (3.0), playing);
            process (*p, nullptr, blocksFor (3.0), after);
            process (*p, nullptr, blocksFor (3.0), late);

            INFO ("mode " << mode << ", diffusion " << diffusion << " : crête " << playing.peak << ", puis "
                          << rmsDb (after, 3.0) << " dB, puis " << rmsDb (late, 3.0) << " dB");
            CHECK (playing.finite);
            CHECK (late.finite);
            CHECK (playing.peak < 4.0f);
            CHECK (rmsDb (late, 3.0) < rmsDb (after, 3.0) - 1.0);  // la queue descend toujours, Shimmer compris
        }
}

TEST_CASE ("Reverb : Freeze tient la queue, ignore l'entrée, puis la relâche", "[reverb]")
{
    auto p = cleanReverb (2.0f);
    Source saw;
    saw.saw = true;
    Stats playing, frozen, frozenWithInput, released;

    process (*p, &saw, blocksFor (1.5), playing);
    set (*p, "reverb_freeze", 1.0f);
    process (*p, nullptr, blocksFor (0.5), frozen);   // fondu de 0,1 s
    frozen = {};
    process (*p, nullptr, blocksFor (4.0), frozen);  // 2 x le Decay : sans Freeze, -120 dB
    process (*p, &saw, blocksFor (1.0), frozenWithInput);
    set (*p, "reverb_freeze", 0.0f);
    process (*p, nullptr, blocksFor (6.0), released);
    Stats end;
    process (*p, nullptr, blocksFor (0.5), end);

    const auto heldDb = rmsDb (frozen, 4.0), playDb = rmsDb (playing, 1.5), withInputDb = rmsDb (frozenWithInput, 1.0);
    INFO ("jeu " << playDb << " dB, tenu " << heldDb << " dB, tenu + entrée " << withInputDb << " dB, fin " << end.peak);
    CHECK (heldDb > playDb - 9.0);
    CHECK (std::abs (withInputDb - heldDb) < 1.5);  // l'entrée n'entre plus dans la queue (Mix 100 %)
    CHECK (end.peak < 1.0e-3f);
}

TEST_CASE ("Reverb : niveau du wet proche de l'entrée (réglages par défaut)", "[reverb]")
{
    auto p = makeProcessor();
    set (*p, "reverb_on", 1.0f);
    set (*p, "reverb_mix", 100.0f);
    Source saw;
    saw.saw = true;
    Stats warm, s;
    process (*p, &saw, blocksFor (1.0), warm);
    process (*p, &saw, blocksFor (2.0), s);
    INFO ("gain " << s.gainDb() << " dB");
    CHECK (s.gainDb() > -9.0);
    CHECK (s.gainDb() < 3.0);
}

TEST_CASE ("Reverb : sommation mono (perte mesurée, jamais d'annulation)", "[reverb][mono]")
{
    for (const auto widthPercent : { 0.0f, 100.0f })
    {
        auto p = makeProcessor();
        set (*p, "reverb_on", 1.0f);
        set (*p, "reverb_mix", 100.0f);
        set (*p, "reverb_width", widthPercent);

        Source saw;
        saw.saw = true;
        juce::AudioBuffer<float> buffer (2, defaultBlock);
        juce::MidiBuffer midi;
        double stereoPower = 0.0, monoPower = 0.0;

        for (int b = 0; b < blocksFor (4.0); ++b)
        {
            saw.fill (buffer, defaultBlock);
            buffer.copyFrom (1, 0, buffer, 0, 0, defaultBlock);
            p->processBlock (buffer, midi);

            if (b > blocksFor (1.0))
                for (int i = 0; i < defaultBlock; ++i)
                {
                    const auto l = (double) buffer.getSample (0, i), r = (double) buffer.getSample (1, i);
                    stereoPower += 0.5 * (l * l + r * r);
                    monoPower += 0.25 * (l + r) * (l + r);
                }
        }

        const auto lossDb = 10.0 * std::log10 (monoPower / juce::jmax (1.0e-30, stereoPower));
        INFO ("Width " << widthPercent << " : " << lossDb << " dB en mono");
        CHECK (lossDb > -4.0);

        if (widthPercent == 0.0f)
            CHECK (lossDb > -0.1);
    }
}

TEST_CASE ("Reverb : changer Room, Pre-delay, Freeze ou le mode ne fait pas de clic", "[reverb][clicks]")
{
    const auto on = [] (ChrysalisProcessor& q) { set (q, "reverb_on", 1.0f); set (q, "reverb_mix", 50.0f); };
    const std::vector<std::pair<const char*, std::function<void (ChrysalisProcessor&)>>> changes {
        { "Room 20 -> 90", [] (ChrysalisProcessor& q) { set (q, "reverb_room", 90.0f); } },
        { "Pre-delay 0 -> 200 ms", [] (ChrysalisProcessor& q) { set (q, "reverb_predelay", 200.0f); } },
        { "Freeze", [] (ChrysalisProcessor& q) { set (q, "reverb_freeze", 1.0f); } },
        { "Hall -> Shimmer", [] (ChrysalisProcessor& q) { q.selectMode (q.getRack().indexOf ("reverb"), 4); } },
        { "Hall -> Room", [] (ChrysalisProcessor& q) { q.selectMode (q.getRack().indexOf ("reverb"), 1); } },
        { "Hall -> Plate 78", [] (ChrysalisProcessor& q) { q.selectMode (q.getRack().indexOf ("reverb"), 6); } },
        { "Hall -> Hall 86", [] (ChrysalisProcessor& q) { q.selectMode (q.getRack().indexOf ("reverb"), 7); } },
        { "Hall -> Cloud", [] (ChrysalisProcessor& q) { q.selectMode (q.getRack().indexOf ("reverb"), 8); } },
    };

    for (const auto& [name, change] : changes)
    {
        bool finite = true;
        const auto ratio = transitionRatio ([&] (ChrysalisProcessor& q) { on (q); set (q, "reverb_room", 20.0f); set (q, "reverb_predelay", 0.0f); },
                                            change, finite);
        INFO (name << " : x" << ratio);
        CHECK (finite);
        CHECK (ratio < clickThreshold);
    }
}

TEST_CASE ("Reverb : silence après la queue, chaque mode", "[reverb][silence]")
{
    for (int mode = 0; mode < 9; ++mode)
    {
        auto p = makeProcessor();
        set (*p, "reverb_on", 1.0f);
        p->selectMode (p->getRack().indexOf ("reverb"), mode);

        Source saw;
        saw.saw = true;
        Stats playing, tail, end;
        process (*p, &saw, blocksFor (1.0), playing);
        process (*p, nullptr, blocksFor (p->getTailLengthSeconds()), tail);
        process (*p, nullptr, blocksFor (0.5), end);

        INFO ("mode " << mode << " : queue déclarée " << p->getTailLengthSeconds() << " s, crête après " << end.peak);
        CHECK (end.finite);
        CHECK (end.peak < 1.0e-4f);
    }
}

TEST_CASE ("Reverb v12 : Size 100 % très grande, niveau tenu, queue qui finit par s'éteindre (§4.5)", "[reverb][size]")
{
    // Course non linéaire : Size 60 % change peu la durée, Size 100 % la multiplie par plus de 20 (Decay 1,5 s).
    double rt[3] {};
    const float sizes[3] { 50.0f, 60.0f, 100.0f };

    for (int i = 0; i < 3; ++i)
    {
        auto p = cleanReverb (1.5f);
        set (*p, "reverb_macro", sizes[i]);
        rt[i] = measuredRt60 (impulseEnergy (*p, i == 2 ? 40.0 : 8.0));
    }

    INFO ("RT60 Size 50 % : " << rt[0] << " s, 60 % : " << rt[1] << " s, 100 % : " << rt[2] << " s");
    CHECK (rt[1] < rt[0] * 1.6);
    CHECK (rt[2] > 20.0);

    for (int mode = 0; mode < 9; ++mode)
    {
        // Niveau d'un accord tenu : à Size 100 %, au plus 8 dB au-dessus de Size 50 %.
        double level[2] {};

        for (int i = 0; i < 2; ++i)
        {
            auto p = makeProcessor();
            set (*p, "reverb_on", 1.0f);
            p->selectMode (p->getRack().indexOf ("reverb"), mode);
            set (*p, "reverb_mix", 100.0f);
            set (*p, "reverb_macro", i == 0 ? 50.0f : 100.0f);
            Source saw;
            saw.saw = true;
            Stats warm, s;
            process (*p, &saw, blocksFor (2.0), warm);
            process (*p, &saw, blocksFor (2.0), s);
            level[i] = rmsDb (s, 2.0);
            CHECK (s.finite);
            CHECK (s.peak < 4.0f);
        }

        INFO ("mode " << mode << " : niveau Size 50 % " << level[0] << " dB, 100 % " << level[1] << " dB");
        CHECK (level[1] < level[0] + 8.0);

        // Queue déclarée à l'hôte respectée, même à Size 100 % (Shimmer compris : pas de larsen).
        auto p = makeProcessor();
        set (*p, "reverb_on", 1.0f);
        p->selectMode (p->getRack().indexOf ("reverb"), mode);
        set (*p, "reverb_macro", 100.0f);
        Source saw;
        saw.saw = true;
        Stats playing, tail, end;
        process (*p, &saw, blocksFor (1.0), playing);
        process (*p, nullptr, blocksFor (p->getTailLengthSeconds()), tail);
        process (*p, nullptr, blocksFor (0.5), end);
        INFO ("mode " << mode << " : queue déclarée " << p->getTailLengthSeconds() << " s, crête après " << end.peak);
        CHECK (end.finite);
        CHECK (end.peak < 1.0e-4f);
    }
}

TEST_CASE ("Reverb v12 : Shimmer et Size à fond, la queue descend toujours (pas de larsen lent)", "[reverb][size]")
{
    // Avec une durée très longue, le chemin à l'octave finissait par tenir la queue vers -73 dB : Decay est borné.
    for (const auto shimmer : { 5.0f, 30.0f, 60.0f, 100.0f })
    {
        auto p = makeProcessor();
        set (*p, "reverb_on", 1.0f);
        p->selectMode (p->getRack().indexOf ("reverb"), 4);
        set (*p, "reverb_macro", 100.0f);
        set (*p, "reverb_shimmer", shimmer);
        Source saw;
        saw.saw = true;
        Stats playing, early, late;
        process (*p, &saw, blocksFor (1.0), playing);
        process (*p, nullptr, blocksFor (20.0), early);
        process (*p, nullptr, blocksFor (20.0), late);
        process (*p, nullptr, blocksFor (20.0), late);
        INFO ("Shimmer " << shimmer << " % : " << rmsDb (early, 20.0) << " dB puis " << rmsDb (late, 40.0) << " dB");
        CHECK (rmsDb (late, 40.0) < rmsDb (early, 20.0) - 20.0);
    }
}

TEST_CASE ("Reverb v0.11 : Plate, Hall et Cloud, durée, déclin par bande et niveau", "[reverb][era]")
{
    // Durée mesurée proche de Decay (déclin égal dans les trois bandes).
    for (const auto engine : { 1.0f, 2.0f, 3.0f })
        for (const auto decay : { 1.0f, 3.0f })
        {
            auto p = cleanReverb (decay);
            set (*p, "reverb_engine", engine);
            set (*p, "reverb_lowdecay", 1.0f);
            set (*p, "reverb_highdecay", 1.0f);
            const auto rt = measuredRt60 (impulseEnergy (*p, decay * 2.0));
            INFO ("moteur " << engine << ", Decay " << decay << " s : mesuré " << rt << " s");
            CHECK (rt > decay * 0.75);
            CHECK (rt < decay * 1.3);
        }

    // High decay court : la queue tardive perd ses aigus.
    for (const auto engine : { 1.0f, 2.0f, 3.0f })
    {
        double brightness[2] {};

        for (int i = 0; i < 2; ++i)
        {
            auto p = cleanReverb (3.0f);
            set (*p, "reverb_engine", engine);
            set (*p, "reverb_highdecay", i == 0 ? 1.0f : 0.2f);
            juce::AudioBuffer<float> buffer (2, defaultBlock);
            juce::MidiBuffer midi;
            double slope = 0.0, energy = 0.0;
            float previous = 0.0f;

            for (int b = 0; b < blocksFor (1.6); ++b)
            {
                buffer.clear();

                if (b == 0)
                    buffer.setSample (0, 0, 1.0f), buffer.setSample (1, 0, 1.0f);

                p->processBlock (buffer, midi);

                if (b > blocksFor (1.0))
                    for (int n = 0; n < defaultBlock; ++n)
                    {
                        const auto x = buffer.getSample (0, n);
                        slope += (x - previous) * (x - previous);
                        energy += x * x;
                        previous = x;
                    }
            }

            brightness[i] = slope / (energy + 1.0e-30);
        }

        INFO ("moteur " << engine << " : aigus x1 " << brightness[0] << ", x0,2 " << brightness[1]);
        CHECK (brightness[1] < 0.5 * brightness[0]);
    }

    // Niveau de chaque mode : proche du réseau d'origine.
    for (int mode = 0; mode < 9; ++mode)
    {
        auto p = makeProcessor();
        set (*p, "reverb_on", 1.0f);
        p->selectMode (p->getRack().indexOf ("reverb"), mode);
        set (*p, "reverb_mix", 100.0f);
        Source saw;
        saw.saw = true;
        Stats warm, s;
        process (*p, &saw, blocksFor (3.0), warm);
        process (*p, &saw, blocksFor (3.0), s);
        INFO ("mode " << mode << " : " << s.gainDb() << " dB");
        CHECK (s.gainDb() > (mode < 6 ? -16.0 : -9.0));  // Room et Vintage : -12 et -14 dB depuis la v9 (voir docs/ANALYSE-v0.11.md)
        CHECK (s.gainDb() < 3.0);
    }
}
