#include "helpers/AudioTestHelpers.h"

#include <catch2/catch_test_macros.hpp>

using namespace TestAudio;

namespace
{
    // Joue un réglage 2,5 s en dents de scie et renvoie les mesures (après 0,5 s de mise en route).
    Stats levelOf (const std::function<void (ChrysalisProcessor&)>& setup)
    {
        auto p = makeProcessor();
        setup (*p);
        Source saw;
        saw.saw = true;
        Stats warm, s;
        process (*p, &saw, blocksFor (0.5), warm);
        process (*p, &saw, blocksFor (2.0), s);
        return s;
    }

    struct Change
    {
        const char* name;
        std::function<void (ChrysalisProcessor&)> setup, change;
    };

    void checkNoClick (const Change& c)
    {
        bool finite = true;
        const auto ratio = transitionRatio (c.setup, c.change, finite);
        INFO (c.name << " : x" << ratio);
        CHECK (finite);
        CHECK (ratio < clickThreshold);
    }

    // Chaque effet seul, avec des réglages extrêmes (feedback au maximum) : le pire cas pour la queue.
    const std::vector<std::pair<const char*, std::function<void (ChrysalisProcessor&)>>> extremeEffects {
        { "chorus 6 voix, depth 100 %, delay 35 ms", [] (ChrysalisProcessor& p) {
              set (p, "chorus_on", 1.0f); set (p, "chorus_voices", 2.0f); set (p, "chorus_depth", 100.0f); set (p, "chorus_delay", 35.0f); } },
        { "chorus 6 voix, depth 100 %, delay 6 ms, 5 Hz", [] (ChrysalisProcessor& p) {
              set (p, "chorus_on", 1.0f); set (p, "chorus_voices", 2.0f); set (p, "chorus_depth", 100.0f); set (p, "chorus_delay", 6.0f); set (p, "chorus_rate", 5.0f); } },
        { "phaser fb +100 %", [] (ChrysalisProcessor& p) { set (p, "phaser_on", 1.0f); set (p, "phaser_feedback", 100.0f); } },
        { "phaser fb -100 %", [] (ChrysalisProcessor& p) { set (p, "phaser_on", 1.0f); set (p, "phaser_feedback", -100.0f); } },
        { "EQ +12 dB partout", [] (ChrysalisProcessor& p) {
              set (p, "eq_on", 1.0f); set (p, "eq_low", 12.0f); set (p, "eq_mid", 12.0f); set (p, "eq_high", 12.0f); } },
        { "distorsion drive 100 %", [] (ChrysalisProcessor& p) { set (p, "dist_on", 1.0f); set (p, "dist_drive", 100.0f); } },
    };
}

TEST_CASE ("Chorus seul, 100 % wet : niveau proche de l'entrée", "[effects][chorus]")
{
    for (auto voices : { 0.0f, 1.0f, 2.0f })
        for (auto width : { 0.0f, 100.0f })
            for (auto depth : { 0.0f, 100.0f })
                for (auto delay : { 6.0f, 35.0f })
                {
                    const auto s = levelOf ([=] (ChrysalisProcessor& p)
                    {
                        set (p, "chorus_on", 1.0f);
                        set (p, "chorus_mix", 100.0f);
                        set (p, "chorus_voices", voices);
                        set (p, "chorus_width", width);
                        set (p, "chorus_depth", depth);
                        set (p, "chorus_delay", delay);
                    });

                    INFO ("voix " << (2 + 2 * (int) voices) << ", width " << width << ", depth " << depth
                                  << ", delay " << delay << " ms : " << s.gainDb() << " dB, crête " << s.peak);
                    CHECK (s.finite);
                    CHECK (std::abs (s.gainDb()) < 4.5);
                    CHECK (s.peak < 2.0f);
                }
}

TEST_CASE ("Phaser : passe-tout et niveaux", "[effects][phaser]")
{
    // Un passe-tout ne change pas le niveau : wet seul sans feedback = 0 dB.
    const auto allPass = levelOf ([] (ChrysalisProcessor& p) {
        set (p, "phaser_on", 1.0f); set (p, "phaser_mix", 100.0f); set (p, "phaser_feedback", 0.0f); });
    CHECK (allPass.finite);
    CHECK (std::abs (allPass.gainDb()) < 1.0);

    for (auto fb : { -90.0f, -50.0f, 0.0f, 50.0f, 90.0f })
        for (auto stages : { 0.0f, 2.0f })
        {
            const auto s = levelOf ([=] (ChrysalisProcessor& p) {
                set (p, "phaser_on", 1.0f); set (p, "phaser_feedback", fb); set (p, "phaser_stages", stages); });
            INFO ("phaser " << (stages > 1.0f ? 8 : 4) << " étages, fb " << fb << " : " << s.gainDb() << " dB");
            CHECK (s.finite);
            CHECK (std::abs (s.gainDb()) < 4.5);
            CHECK (s.peak < 2.0f);
        }
}

namespace
{
    // Gain (dB) d'un sinus pur à travers le plugin, après 0,5 s de mise en place.
    double sineGainDb (const std::function<void (ChrysalisProcessor&)>& setup, double frequency)
    {
        auto p = makeProcessor();
        setup (*p);
        juce::AudioBuffer<float> buffer (2, defaultBlock);
        juce::MidiBuffer midi;
        double phase = 0.0, in = 0.0, out = 0.0;
        const auto warm = blocksFor (0.5), total = blocksFor (1.5);

        for (int b = 0; b < total; ++b)
        {
            for (int i = 0; i < defaultBlock; ++i)
            {
                const auto v = 0.25f * (float) std::sin (juce::MathConstants<double>::twoPi * phase);
                phase += frequency / defaultRate;
                buffer.setSample (0, i, v);
                buffer.setSample (1, i, v);

                if (b >= warm)
                    in += 2.0 * v * v;
            }

            p->processBlock (buffer, midi);

            if (b >= warm)
                for (int ch = 0; ch < 2; ++ch)
                    for (int i = 0; i < defaultBlock; ++i)
                        out += buffer.getSample (ch, i) * buffer.getSample (ch, i);
        }

        return 10.0 * std::log10 ((out + 1e-20) / (in + 1e-20));
    }
}

TEST_CASE ("EQ : neutre transparent, réglages efficaces", "[effects][eq]")
{
    const auto flat = levelOf ([] (ChrysalisProcessor& p) { set (p, "eq_on", 1.0f); });
    CHECK (std::abs (flat.gainDb()) < 0.2);

    // High +12 dB : les aigus passent nettement devant les graves ; le niveau global reste compensé.
    auto highBoost = [] (ChrysalisProcessor& p) { set (p, "eq_on", 1.0f); set (p, "eq_high", 12.0f); set (p, "eq_highfreq", 3000.0f); };
    CHECK (sineGainDb (highBoost, 8000.0) - sineGainDb (highBoost, 200.0) > 10.0);

    const auto boosted = levelOf (highBoost);
    CHECK (std::abs (boosted.gainDb()) < 6.0);

    const auto lowPassed = levelOf ([] (ChrysalisProcessor& p) { set (p, "eq_on", 1.0f); set (p, "eq_filter", -100.0f); });
    CHECK (lowPassed.gainDb() < -10.0);
}

TEST_CASE ("EQ v12 : gains jusqu'à 24 dB, 24 dB/oct, mode Extreme, compensation et limiteur doux (§4.2)", "[effects][eq]")
{
    // +24 dB d'aigus (avant : 12 au plus) : écart aigus / graves de plus de 18 dB.
    auto huge = [] (ChrysalisProcessor& p) { set (p, "eq_on", 1.0f); set (p, "eq_high", 24.0f); set (p, "eq_highfreq", 3000.0f); };
    CHECK (sineGainDb (huge, 10000.0) - sineGainDb (huge, 150.0) > 18.0);

    // Filtre passe-bas vers 1 kHz : à 8 kHz, le 24 dB/oct coupe bien plus que le 12 dB/oct.
    auto lowPass = [] (float slope)
    {
        return [slope] (ChrysalisProcessor& p) { set (p, "eq_on", 1.0f); set (p, "eq_filter", -60.0f); set (p, "eq_slope", slope); };
    };
    const auto at12 = sineGainDb (lowPass (0.0f), 8000.0), at24 = sineGainDb (lowPass (1.0f), 8000.0);
    CHECK (at24 < at12 - 15.0);
    CHECK (at24 < -40.0);

    // Pas de bosse en 24 dB/oct (Butterworth) : sous la coupure, le gain reste proche de 0 dB.
    CHECK (std::abs (sineGainDb (lowPass (1.0f), 200.0)) < 1.0);

    // Extreme : courbe radicale mais niveau tenu (compensation), jamais de crête qui s'envole.
    const auto extreme = levelOf ([] (ChrysalisProcessor& p) { set (p, "eq_on", 1.0f); p.selectMode (p.getRack().indexOf ("eq"), 4); });
    CHECK (extreme.finite);
    CHECK (std::abs (extreme.gainDb()) < 6.0);
    CHECK (extreme.peak < 2.0f);

    // Shine : fin au milieu, radical aux bouts (course non linéaire).
    auto shine = [] (float macro)
    {
        return [macro] (ChrysalisProcessor& p) { set (p, "eq_on", 1.0f); set (p, "eq_macro", macro); };
    };
    auto tilt = [&] (float macro) { return sineGainDb (shine (macro), 10000.0) - sineGainDb (shine (macro), 150.0); };
    const auto mild = tilt (60.0f), full = tilt (100.0f), dark = tilt (0.0f);
    CHECK (mild > 0.5);
    CHECK (mild < 4.0);
    CHECK (full > 18.0);
    CHECK (dark < -18.0);

    // Toutes les extrémités ensemble, aux trois fréquences d'échantillonnage : stable, fini, sous +6 dBFS.
    for (const auto rate : { 44100.0, 48000.0, 96000.0 })
    {
        auto p = makeProcessor (rate);
        set (*p, "eq_on", 1.0f);
        set (*p, "eq_low", 24.0f);
        set (*p, "eq_lowfreq", 30.0f);
        set (*p, "eq_mid", 24.0f);
        set (*p, "eq_high", 24.0f);
        set (*p, "eq_highfreq", 16000.0f);
        set (*p, "eq_tilt", 24.0f);
        set (*p, "eq_slope", 1.0f);
        set (*p, "eq_filter", 100.0f);
        Source saw;
        saw.saw = true;
        saw.sampleRate = rate;
        Stats s;
        process (*p, &saw, blocksFor (2.0, rate), s);
        INFO (rate);
        CHECK (s.finite);
        CHECK (s.peak < 2.0f);
    }
}

TEST_CASE ("Bouger les réglages ne fait pas de clic", "[effects][clicks]")
{
    auto chorusOn = [] (ChrysalisProcessor& p) { set (p, "chorus_on", 1.0f); };
    auto phaserOn = [] (ChrysalisProcessor& p) { set (p, "phaser_on", 1.0f); set (p, "phaser_feedback", 50.0f); };
    auto eqOn = [] (ChrysalisProcessor& p) { set (p, "eq_on", 1.0f); };
    auto distOn = [] (ChrysalisProcessor& p) { set (p, "dist_on", 1.0f); };

    const std::vector<Change> changes {
        { "Chorus 2 -> 6 voix", chorusOn, [] (ChrysalisProcessor& p) { set (p, "chorus_voices", 2.0f); } },
        { "Chorus Delay 12 -> 35 ms", chorusOn, [] (ChrysalisProcessor& p) { set (p, "chorus_delay", 35.0f); } },
        { "Chorus Width 40 -> 100", chorusOn, [] (ChrysalisProcessor& p) { set (p, "chorus_width", 100.0f); } },
        { "Chorus Rate -> 5 Hz", chorusOn, [] (ChrysalisProcessor& p) { set (p, "chorus_rate", 5.0f); } },
        { "Chorus Low cut Off -> 800 Hz", chorusOn, [] (ChrysalisProcessor& p) { set (p, "chorus_lowcut", 800.0f); } },
        { "Chorus On -> Off", chorusOn, [] (ChrysalisProcessor& p) { set (p, "chorus_on", 0.0f); } },
        { "Phaser 4 -> 8 étages", phaserOn, [] (ChrysalisProcessor& p) { set (p, "phaser_stages", 2.0f); } },
        { "Phaser Center -> 4 kHz", phaserOn, [] (ChrysalisProcessor& p) { set (p, "phaser_center", 4000.0f); } },
        { "Phaser Feedback +50 -> -90", phaserOn, [] (ChrysalisProcessor& p) { set (p, "phaser_feedback", -90.0f); } },
        { "Phaser On -> Off", phaserOn, [] (ChrysalisProcessor& p) { set (p, "phaser_on", 0.0f); } },
        { "EQ Low 0 -> +12 dB", eqOn, [] (ChrysalisProcessor& p) { set (p, "eq_low", 12.0f); } },
        { "EQ Mid 0 -> -12 dB", eqOn, [] (ChrysalisProcessor& p) { set (p, "eq_mid", -12.0f); } },
        { "EQ Tilt -12 -> +12 dB", [] (ChrysalisProcessor& p) { set (p, "eq_on", 1.0f); set (p, "eq_tilt", -12.0f); },
          [] (ChrysalisProcessor& p) { set (p, "eq_tilt", 12.0f); } },
        { "EQ Filtre LP -> HP max", [] (ChrysalisProcessor& p) { set (p, "eq_on", 1.0f); set (p, "eq_filter", -60.0f); },
          [] (ChrysalisProcessor& p) { set (p, "eq_filter", 100.0f); } },
        { "Distorsion Soft -> Fold", distOn, [] (ChrysalisProcessor& p) { set (p, "dist_type", 3.0f); } },
        { "Distorsion Drive 40 -> 100", distOn, [] (ChrysalisProcessor& p) { set (p, "dist_drive", 100.0f); } },
        { "Distorsion On -> Off", distOn, [] (ChrysalisProcessor& p) { set (p, "dist_on", 0.0f); } },
    };

    for (const auto& c : changes)
        checkNoClick (c);
}

TEST_CASE ("Silence en entrée = silence en sortie, après la queue", "[effects][silence]")
{
    auto checkTail = [] (const char* name, const std::function<void (ChrysalisProcessor&)>& setup)
    {
        auto p = makeProcessor();
        setup (*p);
        Source saw;
        saw.saw = true;
        Stats playing, tail, end;
        process (*p, &saw, blocksFor (1.0), playing);
        process (*p, nullptr, blocksFor (p->getTailLengthSeconds()), tail);
        process (*p, nullptr, blocksFor (0.5), end);

        INFO (name << " : crête après la queue " << end.peak);
        CHECK (end.finite);
        CHECK (end.peak < 1.0e-4f);  // -80 dB
    };

    for (const auto& [name, setup] : extremeEffects)
        checkTail (name, setup);

    auto p = makeProcessor();

    for (int i = 0; i < p->getPresets().getNumPresets(); ++i)
    {
        const auto presetName = p->getPresets().getName (i);
        checkTail (presetName.toRawUTF8(), [presetName] (ChrysalisProcessor& q) { loadPreset (q, presetName); });
    }
}

TEST_CASE ("Une impulsion reste stable et s'éteint", "[effects][impulse]")
{
    for (const auto& [name, setup] : extremeEffects)
    {
        auto p = makeProcessor();
        setup (*p);

        juce::AudioBuffer<float> buffer (2, defaultBlock);
        juce::MidiBuffer midi;
        float peak = 0.0f, lastPeak = 0.0f;
        bool finite = true;

        for (int b = 0; b < blocksFor (6.0); ++b)
        {
            buffer.clear();

            if (b == 0)
                buffer.setSample (0, 0, 1.0f), buffer.setSample (1, 0, 1.0f);

            p->processBlock (buffer, midi);
            const auto blockPeak = juce::jmax (buffer.getMagnitude (0, 0, defaultBlock), buffer.getMagnitude (1, 0, defaultBlock));
            finite = finite && std::isfinite (blockPeak);
            peak = juce::jmax (peak, blockPeak);
            lastPeak = blockPeak;
        }

        INFO (name << " : crête " << peak << ", fin " << lastPeak);
        CHECK (finite);
        CHECK (peak < 4.0f);
        CHECK (lastPeak < 1.0e-4f);
    }
}

TEST_CASE ("Réglages au hasard à chaque bloc : jamais de NaN ni d'explosion", "[effects][fuzz]")
{
    auto p = makeProcessor();
    juce::Random random (1234);
    Source saw;
    saw.saw = true;
    Stats s;

    process (*p, &saw, blocksFor (15.0), s, defaultBlock, [&] (int block)
    {
        for (auto* param : p->getParameters())
            if (random.nextFloat() < 0.15f)
                param->setValueNotifyingHost (random.nextFloat());

        set (*p, ParamIDs::outputGain, 0.0f);

        // Output des modules (modèle Amount, ±12 dB) : un gain voulu, pas une explosion ; à 0 dB ici.
        for (const auto& module : p->getRack().getModules())
            if (module->getInfo().amountModel)
                set (*p, module->getInfo().id + "_output", 0.0f);

        // De temps en temps, on change aussi l'ordre de la chaîne.
        if (block % 50 == 0)
            p->moveModule (random.nextInt ((int) p->getRack().getModules().size()), random.nextBool() ? 1 : -1);
    });

    CHECK (s.finite);
    CHECK (s.peak < 4.0f);
}
