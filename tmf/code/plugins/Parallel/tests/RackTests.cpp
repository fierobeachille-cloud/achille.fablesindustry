#include <catch2/catch_test_macros.hpp>

#include "PluginProcessor.h"
#include "TestSignals.h"

#include <iostream>
#include <memory>

namespace
{
    RackSettings silentSettings()
    {
        RackSettings s;

        for (int i = 0; i < Params::numModules; ++i)
        {
            const auto& spec = Params::modules()[(size_t) i];
            s.mode[(size_t) i] = spec.defaultMode;
            s.knob[(size_t) i] = spec.knobDefault;
            s.level[(size_t) i] = 0.0f;
            s.on[(size_t) i] = true;
        }

        s.duck = 0.0f;
        return s;
    }

    // Passe un signal dans un rack neuf, bloc par bloc ; renvoie la sortie (2 canaux).
    juce::AudioBuffer<float> render (const RackSettings& s, const juce::AudioBuffer<float>& input, double sampleRate,
                                     int block = 256, std::function<void (int, RackSettings&)> automation = {})
    {
        auto rack = std::make_unique<Rack>();
        rack->prepare (sampleRate, block);
        juce::AudioBuffer<float> out (2, input.getNumSamples());
        TransportInfo transport;
        transport.bpm = 120.0;
        auto settings = s;

        for (int start = 0; start < input.getNumSamples(); start += block)
        {
            const auto n = juce::jmin (block, input.getNumSamples() - start);

            if (automation)
                automation (start, settings);

            const float* in[2] { input.getReadPointer (0, start), input.getReadPointer (juce::jmin (1, input.getNumChannels() - 1), start) };
            float* o[2] { out.getWritePointer (0, start), out.getWritePointer (1, start) };
            rack->process (in, input.getNumChannels(), o, 2, n, settings, transport);
        }

        return out;
    }

    bool identical (const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b)
    {
        for (int c = 0; c < a.getNumChannels(); ++c)
            for (int i = 0; i < a.getNumSamples(); ++i)
                if (a.getSample (c, i) != b.getSample (c, i))
                    return false;

        return true;
    }
}

TEST_CASE ("Tous les FX LEVEL à zéro : silence exact, aucune voix sèche", "[rack]")
{
    const auto voice = TestSignals::voice (48000.0, 2.0);
    const auto out = render (silentSettings(), voice, 48000.0);
    CHECK (out.getMagnitude (0, out.getNumSamples()) == 0.0f);
}

TEST_CASE ("Chaque module seul est audible, fini, et ne renvoie pas la voix sèche", "[rack]")
{
    const double sr = 48000.0;
    const auto voice = TestSignals::voice (sr, 3.0);

    for (int m = 0; m < Params::numModules; ++m)
        for (int mode = 0; mode < Params::modules()[(size_t) m].modes.size(); ++mode)
        {
            auto s = silentSettings();
            s.level[(size_t) m] = 100.0f;
            s.mode[(size_t) m] = mode;
            const auto out = render (s, voice, sr);
            INFO (Params::modules()[(size_t) m].name << " / " << Params::modules()[(size_t) m].modes[mode]);
            CHECK (TestSignals::allFinite (out));
            CHECK (TestSignals::rmsDb (out) > -45.0f);

            // Pas de dry : la sortie ne doit pas être la voix elle-même (corrélation < 0,99 à décalage nul).
            double xy = 0.0, xx = 0.0, yy = 0.0;

            for (int i = 0; i < voice.getNumSamples(); ++i)
            {
                const double x = voice.getSample (0, i), y = out.getSample (0, i);
                xy += x * y; xx += x * x; yy += y * y;
            }

            const auto correlation = xy / std::sqrt (xx * yy + 1.0e-30);
            CHECK (correlation < 0.99);
        }
}

TEST_CASE ("SLAP : un écho court, rien avant 55 ms, modes distincts, Vintage plus sombre", "[slap]")
{
    const double sr = 48000.0;
    // Salve courte (4 ms de 800 Hz en Hann, crête 0,5) : une impulsion d'un seul échantillon ne représente pas une voix
    // (la limitation de pente de Vintage l'aplatit, ce qui est voulu).
    juce::AudioBuffer<float> impulse (2, (int) sr);
    impulse.clear();
    const auto burst = (int) (0.004 * sr);

    for (int i = 0; i < burst; ++i)
    {
        const auto w = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) i / (float) burst);
        const auto x = 0.5f * w * std::sin (juce::MathConstants<float>::twoPi * 800.0f * (float) i / (float) sr);
        impulse.setSample (0, 100 + i, x);
        impulse.setSample (1, 100 + i, x);
    }

    std::array<float, 3> highShare {};

    for (int mode = 0; mode < 3; ++mode)
    {
        auto s = silentSettings();
        s.level[Params::slap] = 100.0f;
        s.mode[Params::slap] = mode;
        s.knob[Params::slap] = 100.0f;  // 100 ms
        const auto out = render (s, impulse, sr);

        // Rien avant l'écho (100 ms après l'impulsion).
        CHECK (out.getMagnitude (0, 0, 100 + (int) (0.09 * sr)) < 1.0e-4f);

        // Écho principal autour de 100 ms ; la deuxième répétition est bien plus faible (< -14 dB).
        const auto firstStart = 100 + (int) (0.095 * sr), length = (int) (0.025 * sr);
        const auto first = out.getMagnitude (0, firstStart, length);
        const auto second = out.getMagnitude (0, firstStart + (int) (0.1 * sr), length);
        INFO ("mode " << mode << " first " << first << " second " << second);
        CHECK (first > 0.05f);
        CHECK (second < first * 0.2f);
        CHECK (TestSignals::allFinite (out));
    }

    const auto voice = TestSignals::voice (sr, 3.0);

    for (int mode = 0; mode < 3; ++mode)
    {
        auto s = silentSettings();
        s.level[Params::slap] = 100.0f;
        s.mode[Params::slap] = mode;
        highShare[(size_t) mode] = TestSignals::highShareDb (render (s, voice, sr), sr, 3000.0f);
    }

    INFO ("Part > 3 kHz : Clean " << highShare[0] << " dB, Tape " << highShare[1] << " dB, Vintage " << highShare[2] << " dB");
    CHECK (highShare[1] < highShare[0] - 2.0f);
    CHECK (highShare[2] < highShare[1] - 2.0f);
}

TEST_CASE ("SLAP : TIME et changement de mode sans clic", "[slap]")
{
    const double sr = 48000.0;
    const auto voice = TestSignals::voice (sr, 4.0);
    auto s = silentSettings();
    s.level[Params::slap] = 100.0f;
    const auto reference = render (s, voice, sr);

    const auto moved = render (s, voice, sr, 256, [sr] (int start, RackSettings& st)
    {
        const auto t = start / sr;
        st.knob[Params::slap] = 55.0f + 125.0f * (float) (0.5 + 0.5 * std::sin (t * 3.0));  // balayage de TIME
        st.mode[Params::slap] = ((int) (t * 2.0)) % 3;                                      // mode toutes les 0,5 s
    });

    INFO ("saut max référence " << TestSignals::maxStep (reference) << ", automatisé " << TestSignals::maxStep (moved));
    CHECK (TestSignals::allFinite (moved));
    CHECK (TestSignals::maxStep (moved) < 2.0f * TestSignals::maxStep (reference) + 0.02f);
}

TEST_CASE ("DUCK n'agit que sur Reverb, Delay et Slap", "[duck]")
{
    const double sr = 48000.0;
    const auto voice = TestSignals::voice (sr, 3.0);

    for (int m = 0; m < Params::numModules; ++m)
    {
        auto s = silentSettings();
        s.level[(size_t) m] = 80.0f;
        s.duck = 0.0f;
        const auto dry = render (s, voice, sr);
        s.duck = 100.0f;
        const auto ducked = render (s, voice, sr);
        const auto spec = Params::modules()[(size_t) m];
        INFO (spec.name);

        if (spec.ducked)
            CHECK (TestSignals::rmsDb (ducked) < TestSignals::rmsDb (dry) - 1.0f);
        else
            CHECK (identical (dry, ducked));
    }

    // Slap nettement plus léger que Reverb et Delay.
    auto drop = [&] (Params::Module m)
    {
        auto s = silentSettings();
        s.level[(size_t) m] = 80.0f;
        const auto a = TestSignals::rmsDb (render (s, voice, sr));
        s.duck = 100.0f;
        return a - TestSignals::rmsDb (render (s, voice, sr));
    };

    const auto slapDrop = drop (Params::slap), delayDrop = drop (Params::delay), reverbDrop = drop (Params::reverb);
    INFO ("baisse DUCK 100 % : Slap " << slapDrop << " dB, Delay " << delayDrop << " dB, Reverb " << reverbDrop << " dB");
    CHECK (slapDrop < 0.5f * delayDrop);
    CHECK (slapDrop < 0.5f * reverbDrop);
}

TEST_CASE ("COMP : 0 % = contourné, 100 % = plus compressé avec rattrapage raisonnable", "[comp]")
{
    const double sr = 48000.0;
    const auto voice = TestSignals::voice (sr, 4.0);
    auto s = silentSettings();
    s.level[Params::slap] = 90.0f;
    s.level[Params::doubler] = 90.0f;
    s.level[Params::color] = 70.0f;

    BusComp comp;
    comp.prepare (sr);
    comp.setAmount (0.0f);
    auto copy = voice;
    comp.process (copy.getArrayOfWritePointers(), 2, copy.getNumSamples());
    CHECK (identical (copy, voice));  // 0 % : nul exact

    const auto off = render (s, voice, sr);
    s.comp = 100.0f;
    const auto on = render (s, voice, sr);

    // Dynamique de l'enveloppe (régime installé) : RMS sur 10 ms, écart entre la trame la plus forte et la moyenne des
    // trames sonores. C'est ce qu'un compresseur de bus réduit ; la crête de l'onde elle-même (impulsions glottiques)
    // ne dépend pas de lui.
    const auto crest = [sr] (const juce::AudioBuffer<float>& b)
    {
        const auto frame = (int) (0.01 * sr);
        float maxDb = -200.0f;
        double sum = 0.0;
        int count = 0;

        for (int start = b.getNumSamples() / 2; start + frame <= b.getNumSamples(); start += frame)
        {
            const auto db = TestSignals::rmsDb (b, start, frame);

            if (db > -70.0f)
            {
                maxDb = juce::jmax (maxDb, db);
                sum += db;
                ++count;
            }
        }

        return count > 0 ? maxDb - (float) (sum / count) : 0.0f;
    };

    const auto levelChange = TestSignals::rmsDb (on, on.getNumSamples() / 2) - TestSignals::rmsDb (off, off.getNumSamples() / 2);
    INFO ("dynamique 10 ms : off " << crest (off) << " dB, on " << crest (on) << " dB ; écart de niveau " << levelChange << " dB");
    CHECK (crest (on) < crest (off) - 1.5f);
    CHECK (levelChange > -2.5f);  // le COMP ne doit pas faire disparaître les effets
    CHECK (levelChange < 2.5f);
}

TEST_CASE ("FormantShifter : 0 demi-ton = reconstruction exacte retardée ; un décalage déplace l'enveloppe", "[formant]")
{
    const double sr = 48000.0;
    const auto voice = TestSignals::voice (sr, 2.0);

    FormantShifter shifter;
    shifter.prepare (sr, 2);
    auto out = voice;
    shifter.process (out.getArrayOfWritePointers(), 2, out.getNumSamples());
    const auto latency = shifter.getLatencySamples();
    float maxError = 0.0f;

    for (int i = latency + 1024; i < voice.getNumSamples(); ++i)
        maxError = juce::jmax (maxError, std::abs (out.getSample (0, i) - voice.getSample (0, i - latency)));

    INFO ("erreur max " << maxError << " (latence " << latency << ")");
    CHECK (maxError < 1.0e-4f);

    auto shifted = [&] (float st)
    {
        FormantShifter f;
        f.prepare (sr, 2);
        f.setShiftSemitones (0, st);
        f.setShiftSemitones (1, st);
        f.reset();
        auto b = voice;
        f.process (b.getArrayOfWritePointers(), 2, b.getNumSamples());
        return TestSignals::centroidHz (b, sr);
    };

    // Centre de gravité spectral : il suit le déplacement des formants (la hauteur, elle, ne bouge pas).
    const auto down = shifted (-6.0f), neutral = shifted (0.0f), up = shifted (6.0f);
    INFO ("centroïde : -6 st " << down << " Hz, 0 " << neutral << " Hz, +6 st " << up << " Hz");
    CHECK (up > neutral * 1.12f);
    CHECK (down < neutral / 1.12f);
}

TEST_CASE ("Robustesse : sample rates, tailles de bloc, automation brutale", "[robust]")
{
    for (const auto sr : { 44100.0, 48000.0, 96000.0 })
        for (const auto block : { 64, 256, 1024 })
        {
            const auto voice = TestSignals::voice (sr, 1.5);
            auto s = silentSettings();

            for (auto& l : s.level)
                l = 100.0f;

            s.comp = 60.0f;
            s.duck = 50.0f;
            s.width = 180.0f;
            s.delayToReverb = 50.0f;

            juce::Random random (42);
            const auto out = render (s, voice, sr, block, [&random] (int, RackSettings& st)
            {
                const auto m = random.nextInt (Params::numModules);
                st.mode[(size_t) m] = random.nextInt (Params::modules()[(size_t) m].modes.size());
                st.knob[(size_t) m] = Params::modules()[(size_t) m].knobMin
                                    + random.nextFloat() * (Params::modules()[(size_t) m].knobMax - Params::modules()[(size_t) m].knobMin);
                st.on[(size_t) random.nextInt (Params::numModules)] = random.nextBool() || random.nextBool();
                st.delayDivision = random.nextInt (5);
            });

            INFO ("sr " << sr << " bloc " << block);
            CHECK (TestSignals::allFinite (out));
            CHECK (out.getMagnitude (0, out.getNumSamples()) < 8.0f);
        }
}

TEST_CASE ("Entrée mono, sortie stéréo : les effets stéréo élargissent la voix", "[rack]")
{
    const double sr = 48000.0;
    const auto voice = TestSignals::voice (sr, 2.0, 1);
    auto s = silentSettings();
    s.level[Params::doubler] = 100.0f;
    const auto out = render (s, voice, sr);
    double diff = 0.0;

    for (int i = 0; i < out.getNumSamples(); ++i)
        diff += std::abs (out.getSample (0, i) - out.getSample (1, i));

    CHECK (diff > 1.0);
}

TEST_CASE ("Module coupé : la queue de la réverb continue, le niveau reste réglé", "[rack]")
{
    const double sr = 48000.0;
    const auto voice = TestSignals::voice (sr, 3.0);
    auto s = silentSettings();
    s.level[Params::reverb] = 100.0f;
    s.mode[Params::reverb] = 2;
    const auto cut = (int) (1.25 * sr);

    const auto out = render (s, voice, sr, 256, [cut] (int start, RackSettings& st) { st.on[Params::reverb] = start < cut; });

    // 150 à 400 ms après la coupure : la queue est encore là.
    CHECK (TestSignals::rmsDb (out, cut + (int) (0.15 * sr), (int) (0.25 * sr)) > -60.0f);
}

TEST_CASE ("Processeur : état sauvé puis rechargé, presets", "[state]")
{
    ParallelProcessor a;
    a.loadPreset (5);
    a.getState().getParameter ("comp")->setValueNotifyingHost (0.42f);

    juce::MemoryBlock block;
    a.getStateInformation (block);

    ParallelProcessor b;
    b.setStateInformation (block.getData(), (int) block.getSize());

    for (auto* p : a.getParameters())
        if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (p))
        {
            INFO (ranged->getParameterID());
            CHECK (b.getState().getParameter (ranged->getParameterID())->getValue() == ranged->getValue());
        }

    CHECK (b.getPresetIndex() == 5);
    CHECK (Presets::factory().size() == 23);

    // Chaque preset se charge et produit du son, sans NaN.
    for (int i = 1; i < (int) Presets::factory().size(); ++i)
    {
        ParallelProcessor p;
        p.setPlayConfigDetails (2, 2, 48000.0, 512);
        p.prepareToPlay (48000.0, 512);
        p.loadPreset (i);
        auto voice = TestSignals::voice (48000.0, 2.0);
        juce::MidiBuffer midi;

        for (int start = 0; start + 512 <= voice.getNumSamples(); start += 512)
        {
            juce::AudioBuffer<float> chunk (voice.getArrayOfWritePointers(), 2, start, 512);
            p.processBlock (chunk, midi);
        }

        INFO (Presets::factory()[(size_t) i].name);
        CHECK (TestSignals::allFinite (voice));
        CHECK (TestSignals::rmsDb (voice) > -45.0f);
    }
}

TEST_CASE ("Calibrage : niveau de chaque branche à FX LEVEL 100 %", "[.calibration]")
{
    const double sr = 48000.0;
    const auto voice = TestSignals::voice (sr, 4.0);
    std::cout << "voix : " << TestSignals::rmsDb (voice) << " dB RMS\n";

    for (int m = 0; m < Params::numModules; ++m)
        for (int mode = 0; mode < Params::modules()[(size_t) m].modes.size(); ++mode)
        {
            auto s = silentSettings();
            s.level[(size_t) m] = 100.0f;
            s.mode[(size_t) m] = mode;
            std::cout << Params::modules()[(size_t) m].name << " " << Params::modules()[(size_t) m].modes[mode] << " : "
                      << TestSignals::rmsDb (render (s, voice, sr)) << " dB RMS\n";
        }
}

TEST_CASE ("Diagnostic COMP : chaque module seul, COMP 0 puis 100 %", "[.compcheck]")
{
    const double sr = 48000.0;
    const auto voice = TestSignals::voice (sr, 4.0);

    for (int m = 0; m < Params::numModules; ++m)
    {
        auto s = silentSettings();
        s.level[(size_t) m] = 70.0f;
        const auto off = TestSignals::rmsDb (render (s, voice, sr));
        s.comp = 100.0f;
        const auto on = render (s, voice, sr);
        std::cout << Params::modules()[(size_t) m].name << " : " << off << " -> " << TestSignals::rmsDb (on)
                  << " dB RMS ; 2e moitie " << TestSignals::rmsDb (on, on.getNumSamples() / 2) << "\n";
    }

    // Mélange du preset Vintage Slap : la réverb seule, puis dans le mélange, COMP 0 / 100.
    auto s = silentSettings();
    s.mode[Params::slap] = 2; s.level[Params::slap] = 66.0f;
    s.level[Params::color] = 18.0f; s.mode[Params::reverb] = 0; s.knob[Params::reverb] = 30.0f; s.level[Params::reverb] = 22.0f;
    for (const auto c : { 0.0f, 50.0f, 100.0f })
    {
        s.comp = c;
        const auto out = render (s, voice, sr);
        std::cout << "mix COMP " << c << " : " << TestSignals::rmsDb (out) << " dB, max " << out.getMagnitude (0, out.getNumSamples()) << "\n";
    }
}

namespace
{
    // Bruit aigu (au-dessus de 5 kHz) en salves de 150 ms toutes les 400 ms : un « s » de synthèse.
    juce::AudioBuffer<float> sibilants (double sampleRate, double seconds, float levelDb)
    {
        const auto n = (int) (seconds * sampleRate);
        juce::AudioBuffer<float> b (2, n);
        juce::Random random (77);
        std::array<Svf, 2> hp;
        const auto c = Svf::coeffs (5000.0f, sampleRate);

        for (int i = 0; i < n; ++i)
        {
            const auto on = std::fmod ((double) i / sampleRate, 0.4) < 0.15 ? 1.0f : 0.0f;
            const auto x = hp[1].highPass (hp[0].highPass (random.nextFloat() * 2.0f - 1.0f, c), c) * on;
            b.setSample (0, i, x);
            b.setSample (1, i, x);
        }

        b.applyGain (juce::Decibels::decibelsToGain (levelDb) / juce::jmax (1.0e-9f, b.getRMSLevel (0, 0, n)));
        return b;
    }

    juce::AudioBuffer<float> sendFiltered (const juce::AudioBuffer<float>& input, double sampleRate, bool deEss)
    {
        juce::AudioBuffer<float> out (2, input.getNumSamples());
        const float* in[2] { input.getReadPointer (0), input.getReadPointer (1) };
        float* o[2] { out.getWritePointer (0), out.getWritePointer (1) };

        if (deEss)
        {
            SendFilter f;
            f.prepare (sampleRate);
            f.process (in, o, input.getNumSamples());
        }
        else  // référence : le coupe-bas seul
        {
            std::array<Svf, 2> hp;
            const auto c = Svf::coeffs (SendFilter::lowCutHz, sampleRate);

            for (int ch = 0; ch < 2; ++ch)
                for (int i = 0; i < input.getNumSamples(); ++i)
                    o[ch][i] = hp[(size_t) ch].highPass (in[ch][i], c);
        }

        return out;
    }
}

TEST_CASE ("Envois : coupe-bas, de-esser qui ne touche pas les voyelles, quel que soit le niveau", "[prep]")
{
    const double sr = 48000.0;

    // Voyelles : la sortie est le signal coupé à 120 Hz, à 0,3 dB près.
    const auto voice = TestSignals::voice (sr, 3.0);
    const auto vowelLoss = TestSignals::rmsDb (sendFiltered (voice, sr, false)) - TestSignals::rmsDb (sendFiltered (voice, sr, true));
    INFO ("voyelles : " << vowelLoss << " dB");
    CHECK (std::abs (vowelLoss) < 0.3f);

    // Sifflantes : au moins 6 dB de moins, et la même réduction (à 1 dB près) à -36 et à -12 dBFS.
    std::array<float, 2> reduction {};

    for (size_t k = 0; k < 2; ++k)
    {
        const auto s = sibilants (sr, 3.0, k == 0 ? -36.0f : -12.0f);
        reduction[k] = TestSignals::rmsDb (sendFiltered (s, sr, false)) - TestSignals::rmsDb (sendFiltered (s, sr, true));
    }

    INFO ("sifflantes : " << reduction[0] << " dB à -36 dBFS, " << reduction[1] << " dB à -12 dBFS");
    CHECK (reduction[0] > 6.0f);
    CHECK (std::abs (reduction[0] - reduction[1]) < 1.0f);

    // Grave : 50 Hz baisse de plus de 10 dB.
    juce::AudioBuffer<float> low (2, (int) sr);

    for (int i = 0; i < low.getNumSamples(); ++i)
        for (int c = 0; c < 2; ++c)
            low.setSample (c, i, 0.25f * std::sin (juce::MathConstants<float>::twoPi * 50.0f * (float) i / (float) sr));

    const auto lowOut = sendFiltered (low, sr, true);
    CHECK (TestSignals::rmsDb (lowOut, low.getNumSamples() / 2) - TestSignals::rmsDb (low, low.getNumSamples() / 2) < -10.0f);
}

TEST_CASE ("Grain du Slap et de COLOR : le même quel que soit le niveau d'envoi", "[prep]")
{
    const double sr = 48000.0;
    const auto voice = TestSignals::voice (sr, 6.0);
    const auto start = (int) (3.0 * sr);  // le niveau est rattrapé en ~1 s : on mesure sur les 3 dernières

    struct Case { Params::Module module; int mode; float knob; };

    for (const auto& c : { Case { Params::color, 0, 100.0f }, Case { Params::color, 1, 70.0f }, Case { Params::slap, 2, 105.0f } })
    {
        std::array<float, 2> share {}, gain {};

        for (size_t k = 0; k < 2; ++k)
        {
            const auto offsetDb = k == 0 ? -14.0f : 12.0f;
            auto in = voice;
            in.applyGain (juce::Decibels::decibelsToGain (offsetDb));
            auto s = silentSettings();
            s.level[(size_t) c.module] = 100.0f;
            s.mode[(size_t) c.module] = c.mode;
            s.knob[(size_t) c.module] = c.knob;
            s.outputDb = -12.0f;  // sous le plafond de la protection de sortie : on mesure le grain seul
            auto out = render (s, in, sr);
            juce::AudioBuffer<float> tail (out.getArrayOfWritePointers(), 2, start, out.getNumSamples() - start);
            share[k] = TestSignals::highShareDb (tail, sr, 2500.0f);
            gain[k] = TestSignals::rmsDb (tail) - offsetDb;
        }

        INFO (Params::modules()[(size_t) c.module].name << " mode " << c.mode << " : part > 2,5 kHz " << share[0] << " / "
              << share[1] << " dB, gain " << gain[0] << " / " << gain[1] << " dB (voix à -34 / -8 dBFS)");
        CHECK (std::abs (share[0] - share[1]) < 1.5f);
        CHECK (std::abs (gain[0] - gain[1]) < 1.5f);  // le niveau de sortie suit celui de la voix
    }
}

TEST_CASE ("DELAY : FEEDBACK règle le nombre de répétitions, plus sombres quand il monte", "[delay]")
{
    const double sr = 48000.0;
    juce::AudioBuffer<float> burst (2, (int) (4.0 * sr));
    burst.clear();

    for (int i = 0; i < (int) (0.01 * sr); ++i)
    {
        const auto w = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) i / (float) (0.01 * sr));
        const auto x = 0.4f * w * std::sin (juce::MathConstants<float>::twoPi * 1200.0f * (float) i / (float) sr);
        burst.setSample (0, 100 + i, x);
        burst.setSample (1, 100 + i, x);
    }

    std::array<float, 2> late {};

    for (size_t k = 0; k < 2; ++k)
    {
        auto s = silentSettings();
        s.level[Params::delay] = 100.0f;
        s.mode[Params::delay] = 0;
        s.delayDivision = 0;  // 1/4 à 120 BPM = 500 ms
        s.knob[Params::delay] = k == 0 ? 0.0f : 75.0f;
        const auto out = render (s, burst, sr);
        CHECK (TestSignals::allFinite (out));
        late[k] = TestSignals::rmsDb (out, (int) (1.3 * sr), (int) (1.5 * sr));  // 3e répétition et après
    }

    INFO ("après 1,3 s : FEEDBACK 0 % " << late[0] << " dB, 75 % " << late[1] << " dB");
    CHECK (late[1] > late[0] + 20.0f);
    CHECK (Params::delayHighCutHz (75.0f) < Params::delayHighCutHz (0.0f) * 0.5f);
}

namespace
{
    // Retard moyen d'une branche (ms) : centre de gravité temporel de l'énergie de sa réponse à une salve de 30 ms (voix
    // à 150 Hz), moins celui de la salve.
    float branchDelayMs (RackSettings s, double sampleRate)
    {
        juce::AudioBuffer<float> in (2, (int) (0.6 * sampleRate));
        in.clear();
        const auto start = (int) (0.1 * sampleRate), length = (int) (0.03 * sampleRate);

        for (int i = 0; i < length; ++i)
        {
            const auto w = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) i / (float) length);
            const auto x = 0.3f * w * std::sin (juce::MathConstants<float>::twoPi * 150.0f * (float) i / (float) sampleRate);
            in.setSample (0, start + i, x);
            in.setSample (1, start + i, x);
        }

        const auto out = render (s, in, sampleRate);

        auto centroid = [] (const juce::AudioBuffer<float>& b)
        {
            double weighted = 0.0, total = 0.0;

            for (int i = 0; i < b.getNumSamples(); ++i)
            {
                const double e = (double) b.getSample (0, i) * b.getSample (0, i);
                weighted += e * i;
                total += e;
            }

            return total > 0.0 ? weighted / total : 0.0;
        };

        return (float) ((centroid (out) - centroid (in)) * 1000.0 / sampleRate);
    }
}

TEST_CASE ("PITCH : l'octave reste près de la voix", "[pitch]")
{
    const double sr = 48000.0;

    for (int mode = 0; mode < 2; ++mode)
        for (const auto formant : { 0.0f, 5.0f })
        {
            auto s = silentSettings();
            s.level[Params::pitch] = 100.0f;
            s.mode[Params::pitch] = mode;
            s.knob[Params::pitch] = formant;
            const auto ms = branchDelayMs (s, sr);
            std::cout << "Pitch mode " << mode << " formant " << formant << " : " << ms << " ms\n";
            INFO ("mode " << mode << " formant " << formant << " : " << ms << " ms");
            CHECK (ms < (formant == 0.0f ? 24.0f : 34.0f));
        }
}

TEST_CASE ("Protection de sortie : transparente sous -1 dBFS, jamais au-dessus de -0,3 dBFS", "[safety]")
{
    CHECK (Rack::safetyClip (0.5f) == 0.5f);
    CHECK (Rack::safetyClip (-0.89f) == -0.89f);
    CHECK (Rack::safetyClip (4.0f) < 0.967f);
    CHECK (Rack::safetyClip (-4.0f) > -0.967f);

    const double sr = 48000.0;
    auto voice = TestSignals::voice (sr, 2.0);
    voice.applyGain (juce::Decibels::decibelsToGain (14.0f));
    auto s = silentSettings();

    for (int m = 0; m < Params::numModules; ++m)
        s.level[(size_t) m] = 100.0f;

    s.outputDb = 12.0f;
    const auto out = render (s, voice, sr);
    CHECK (TestSignals::allFinite (out));
    CHECK (out.getMagnitude (0, out.getNumSamples()) < 0.967f);
}

TEST_CASE ("THROW : la voix part dans le Delay le temps du geste, la traîne sonne, puis tout revient", "[throw]")
{
    const double sr = 48000.0;
    const auto voice = TestSignals::voice (sr, 9.0);
    auto s = silentSettings();
    s.on[Params::delay] = false;  // Delay coupé et à 0 : seul le THROW le fait jouer

    const auto quiet = render (s, voice, sr);
    CHECK (quiet.getMagnitude (0, quiet.getNumSamples()) == 0.0f);

    const auto out = render (s, voice, sr, 256, [sr] (int start, RackSettings& r) { r.throwOn = start < (int) (0.5 * sr); });
    const auto tail = TestSignals::rmsDb (out, (int) (0.6 * sr), (int) (1.5 * sr));
    INFO ("traîne après le relâchement : " << tail << " dB");
    CHECK (tail > -40.0f);
    // 4 s de maintien + 2 s de retour : à 7 s le Delay est revenu à 0.
    CHECK (out.getMagnitude ((int) (7.5 * sr), (int) (1.4 * sr)) < 1.0e-6f);
}

TEST_CASE ("SOLO : seul le module choisi joue", "[solo]")
{
    const double sr = 48000.0;
    const auto voice = TestSignals::voice (sr, 2.0);
    auto s = silentSettings();
    s.level[Params::delay] = 60.0f;
    s.level[Params::reverb] = 60.0f;
    s.level[Params::doubler] = 60.0f;
    s.delayToReverb = 40.0f;

    auto alone = s;
    alone.level[Params::delay] = alone.level[Params::doubler] = 0.0f;
    s.solo = Params::reverb;
    CHECK (identical (render (s, voice, sr), render (alone, voice, sr)));
}

TEST_CASE ("DUCK FAST : la réverb revient plus vite entre les mots", "[duck]")
{
    const double sr = 48000.0;
    const auto voice = TestSignals::voice (sr, 4.2);
    std::array<float, 2> gapReduction {};

    for (size_t k = 0; k < 2; ++k)
    {
        Ducker d;
        d.prepare (sr);
        d.setFast (k == 1);
        std::vector<float> reduction ((size_t) voice.getNumSamples());
        d.process (voice.getArrayOfReadPointers(), 2, voice.getNumSamples(), 1.0f, reduction.data());

        // Moyenne de la réduction dans les silences entre syllabes (de 0,26 à 0,42 s de chaque cycle), après 1 s.
        double sum = 0.0;
        int count = 0;

        for (int i = (int) sr; i < voice.getNumSamples(); ++i)
            if (std::fmod ((double) i / sr, 0.42) > 0.30)
            {
                sum += reduction[(size_t) i];
                ++count;
            }

        gapReduction[k] = (float) (sum / juce::jmax (1, count));
    }

    INFO ("réduction moyenne entre les syllabes : Slow " << gapReduction[0] << " dB, Fast " << gapReduction[1] << " dB");
    CHECK (gapReduction[1] < gapReduction[0] * 0.6f);
}

TEST_CASE ("FX LEVEL en dB, presets utilisateur sauvés puis rechargés", "[state]")
{
    CHECK (Params::levelText (100.0f) == "0.0 dB");
    CHECK (Params::levelText (50.0f) == "-12 dB");
    CHECK (Params::levelText (0.0f) == "-inf dB");

    ParallelProcessor p;
    auto& apvts = p.getState();
    auto set = [&apvts] (const char* id, float real)
    {
        auto* param = apvts.getParameter (id);
        param->setValueNotifyingHost (param->convertTo0to1 (real));
    };

    set ("reverb_level", 63.0f);
    set ("delay_reverb", 40.0f);
    set ("duck_speed", 1.0f);
    const juce::String name ("zz Test PARALLEL (supprime)");
    REQUIRE (p.saveUserPreset (name));
    const auto file = ParallelProcessor::userPresetFolder().getChildFile (name + ".parallelpreset");
    CHECK (file.existsAsFile());
    CHECK (p.getPresetName() == name);

    p.loadPreset (0);
    CHECK (apvts.getRawParameterValue ("reverb_level")->load() == 0.0f);
    REQUIRE (p.loadUserPreset (file));
    CHECK (std::abs (apvts.getRawParameterValue ("reverb_level")->load() - 63.0f) < 0.05f);
    CHECK (std::abs (apvts.getRawParameterValue ("delay_reverb")->load() - 40.0f) < 0.05f);
    CHECK (apvts.getRawParameterValue ("duck_speed")->load() == 1.0f);
    CHECK (p.getPresetName() == name);
    CHECK (! p.isPresetModified());
    file.deleteFile();
}

TEST_CASE ("BYPASS : jamais la voix sèche, les traînes finissent, Alt + clic les coupe", "[bypass]")
{
    const double sr = 48000.0;
    const auto voice = TestSignals::voice (sr, 4.0);
    auto s = silentSettings();

    for (int m = 0; m < Params::numModules; ++m)
        s.level[(size_t) m] = 100.0f;

    // Contourné dès le départ : silence exact (aucun module, aucune voix sèche).
    auto bypassed = s;
    bypassed.bypass = true;
    const auto silent = render (bypassed, voice, sr);
    CHECK (silent.getMagnitude (0, silent.getNumSamples()) == 0.0f);

    // Contourné à 1,5 s : la Reverb finit sa queue ; un module sans queue (Doubler) s'arrête.
    const auto at = (int) (1.5 * sr);
    auto reverbOnly = silentSettings();
    reverbOnly.level[Params::reverb] = 100.0f;
    const auto tail = render (reverbOnly, voice, sr, 256, [at] (int start, RackSettings& r) { r.bypass = start >= at; });
    const auto tailDb = TestSignals::rmsDb (tail, at + (int) (0.1 * sr), (int) (0.3 * sr));
    INFO ("queue de la réverb après le bypass : " << tailDb << " dB");
    CHECK (tailDb > -60.0f);

    auto doublerOnly = silentSettings();
    doublerOnly.level[Params::doubler] = 100.0f;
    const auto stopped = render (doublerOnly, voice, sr, 256, [at] (int start, RackSettings& r) { r.bypass = start >= at; });
    CHECK (stopped.getMagnitude (at + (int) (0.1 * sr), (int) (0.5 * sr)) < 1.0e-3f);

    // Alt + clic : traînes coupées en 50 ms ; à la sortie du bypass, la Reverb rejoue.
    const auto back = (int) (2.5 * sr);
    const auto cut = render (reverbOnly, voice, sr, 256, [at, back] (int start, RackSettings& r)
    {
        r.bypass = start >= at && start < back;
        r.cutTails = start >= at && start < at + 256;  // un seul bloc : la demande est ponctuelle
    });
    CHECK (cut.getMagnitude (at + (int) (0.08 * sr), (int) (0.8 * sr)) < 1.0e-6f);
    CHECK (TestSignals::rmsDb (cut, back + (int) (0.3 * sr), (int) (1.0 * sr)) > -45.0f);
}

TEST_CASE ("BYPASS côté processeur : hôte, presets, étoile « modifié »", "[bypass]")
{
    ParallelProcessor p;
    p.setPlayConfigDetails (2, 2, 48000.0, 512);
    p.prepareToPlay (48000.0, 512);
    REQUIRE (p.getBypassParameter() != nullptr);

    p.loadPreset (3);  // Wide Hall
    p.getBypassParameter()->setValueNotifyingHost (1.0f);
    CHECK (! p.isPresetModified());

    p.loadPreset (2);  // un preset ne change pas le bypass
    CHECK (p.getBypassParameter()->getValue() >= 0.5f);

    // Bypass de l'hôte (processBlockBypassed) : pas de voix sèche.
    p.getBypassParameter()->setValueNotifyingHost (0.0f);
    auto voice = TestSignals::voice (48000.0, 1.0);
    juce::MidiBuffer midi;

    for (int start = 0; start < voice.getNumSamples(); start += 480)  // 1 s = 100 blocs de 480 : tout est traité
    {
        juce::AudioBuffer<float> chunk (voice.getArrayOfWritePointers(), 2, start, 480);
        p.processBlockBypassed (chunk, midi);
    }

    CHECK (voice.getMagnitude (0, voice.getNumSamples()) == 0.0f);
}

TEST_CASE ("Presets d'usine : aucune couche inaudible, divisions conformes aux noms", "[state]")
{
    for (const auto& preset : Presets::factory())
        for (const auto& [id, value] : preset.values)
            if (id.endsWith ("_level"))
            {
                INFO (preset.name << " / " << id << " = " << value);
                CHECK ((value == 0.0 || value >= 22.0));  // sous ~22 % (-26 dB), une couche ne s'entend plus
            }

    for (const auto& preset : Presets::factory())
        if (juce::String (preset.name) == "Ping Pong Eighths")
            for (const auto& [id, value] : preset.values)
                if (id == Params::delayDivision)
                    CHECK (Params::divisionNames()[(int) value] == "1/8");
}

TEST_CASE ("A/B : deux jeux de réglages, bypass et throw hors comparaison ; catégories de presets", "[state]")
{
    ParallelProcessor p;
    auto& apvts = p.getState();
    auto set = [&apvts] (const char* id, float real) { auto* q = apvts.getParameter (id); q->setValueNotifyingHost (q->convertTo0to1 (real)); };
    auto get = [&apvts] (const char* id) { return apvts.getRawParameterValue (id)->load(); };

    p.loadPreset (3);  // Wide Hall dans A
    CHECK (p.getABSlot() == 0);
    p.switchAB();      // B = copie de A
    CHECK (p.getABSlot() == 1);
    CHECK (std::abs (get ("reverb_level") - 72.0f) < 0.05f);

    set ("reverb_level", 20.0f);  // B modifié
    set ("bypass", 1.0f);
    p.switchAB();                 // retour à A
    CHECK (std::abs (get ("reverb_level") - 72.0f) < 0.05f);
    CHECK (p.getPresetName() == "Wide Hall");
    CHECK (get ("bypass") >= 0.5f);  // le bypass ne suit pas la comparaison
    p.switchAB();                 // B retrouvé
    CHECK (std::abs (get ("reverb_level") - 20.0f) < 0.05f);

    for (size_t i = 1; i < Presets::factory().size(); ++i)
    {
        INFO (Presets::factory()[i].name);
        CHECK (Presets::categories().contains (Presets::categoryOf (Presets::factory()[i].name)));
    }
}
