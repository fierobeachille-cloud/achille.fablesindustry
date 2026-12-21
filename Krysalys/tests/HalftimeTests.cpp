#include "helpers/AudioTestHelpers.h"
#include "dsp/modules/Halftime.h"

#include <catch2/catch_test_macros.hpp>

using namespace TestAudio;

namespace
{
    // Hôte factice : tempo et position réglables (lecture, boucle).
    struct FakePlayHead : juce::AudioPlayHead
    {
        double bpm = 120.0, ppq = 0.0;
        bool playing = true;

        juce::Optional<PositionInfo> getPosition() const override
        {
            PositionInfo info;
            info.setBpm (bpm);
            info.setPpqPosition (ppq);
            info.setIsPlaying (playing);
            info.setTimeSignature (juce::AudioPlayHead::TimeSignature { 4, 4 });
            return info;
        }
    };

    // Fréquence dominante approchée par comptage des passages à zéro (canal gauche).
    double zeroCrossingRate (ChrysalisProcessor& p, double frequency, int blocks)
    {
        juce::AudioBuffer<float> buffer (2, defaultBlock);
        juce::MidiBuffer midi;
        double phase = 0.0;
        int crossings = 0, counted = 0;
        float previous = 0.0f;

        for (int b = 0; b < blocks; ++b)
        {
            for (int i = 0; i < defaultBlock; ++i)
            {
                phase += frequency / defaultRate;
                const auto v = (float) std::sin (juce::MathConstants<double>::twoPi * phase) * 0.5f;
                buffer.setSample (0, i, v);
                buffer.setSample (1, i, v);
            }

            p.processBlock (buffer, midi);

            if (b < blocks / 4)
                continue;

            for (int i = 0; i < defaultBlock; ++i)
            {
                const auto x = buffer.getSample (0, i);

                if ((x >= 0.0f) != (previous >= 0.0f))
                    ++crossings;

                previous = x;
                ++counted;
            }
        }

        return crossings * 0.5 * defaultRate / counted;
    }

    // Halftime seul, bande passante complète, pas de fondu entre têtes trop long (mesure de hauteur nette).
    std::unique_ptr<ChrysalisProcessor> halftimeOnly (float speedIndex, float pitch, float division = 4.0f)
    {
        auto p = makeProcessor();
        set (*p, "halftime_on", 1.0f);
        set (*p, "halftime_highcut", 20000.0f);
        set (*p, "halftime_lowcut", 20.0f);
        set (*p, "halftime_speed", speedIndex);
        set (*p, "halftime_pitch", pitch);
        set (*p, "halftime_division", division);  // 1 mesure : de longs passages entre deux raccords
        set (*p, "halftime_smooth", 0.0f);
        return p;
    }

    Halftime& halftimeOf (ChrysalisProcessor& p)
    {
        return *dynamic_cast<Halftime*> (p.getRack().getModules()[(size_t) p.getRack().indexOf ("halftime")].get());
    }
}

TEST_CASE ("HalfTime Tape : la hauteur suit la vitesse (2X = une octave, 1.5X, 3X, 4X)", "[halftime]")
{
    for (const auto& [speed, ratio] : { std::pair { 0.0f, 1.5 }, std::pair { 1.0f, 2.0 }, std::pair { 2.0f, 3.0 }, std::pair { 3.0f, 4.0 } })
    {
        auto p = halftimeOnly (speed, 0.0f);
        const auto measured = zeroCrossingRate (*p, 440.0, blocksFor (6.0));
        INFO ("vitesse " << ratio << "x : " << measured << " Hz mesurés, " << 440.0 / ratio << " Hz attendus");
        CHECK (std::abs (measured - 440.0 / ratio) < 440.0 / ratio * 0.06);
    }
}

TEST_CASE ("HalfTime Keep (Crystal) : la hauteur est conservée", "[halftime]")
{
    auto p = halftimeOnly (1.0f, 1.0f);
    const auto measured = zeroCrossingRate (*p, 440.0, blocksFor (6.0));
    INFO ("fréquence mesurée " << measured << " Hz pour 440 Hz en entrée");
    CHECK (std::abs (measured - 440.0) < 25.0);
}

TEST_CASE ("HalfTime : pas de double attaque en fin de cycle (la tête qui s'éteint ne relit pas la note suivante)", "[halftime]")
{
    // Une note piquée par temps (120 BPM, crête 0,5) ; LOOP 1/4. Avant le correctif, la tête qui s'éteignait lisait
    // au-delà de son segment, donc l'attaque de la note sautée, par-dessus l'attaque du nouveau cycle (crête > 0,6).
    for (const auto& [mode, speed] : { std::pair { 0, 1.0f }, std::pair { 0, 3.0f }, std::pair { 1, 1.0f }, std::pair { 3, 1.0f } })
    {
        auto p = makeProcessor();
        const auto index = p->getRack().indexOf ("halftime");
        set (*p, "halftime_on", 1.0f);
        p->selectMode (index, mode);
        set (*p, "halftime_speed", speed);
        set (*p, "halftime_division", 2.0f);  // 1/4
        set (*p, "halftime_highcut", 20000.0f);
        set (*p, "halftime_lowcut", 20.0f);
        set (*p, "halftime_sub", 0.0f);
        set (*p, "halftime_drive", 0.0f);

        juce::AudioBuffer<float> buffer (2, defaultBlock);
        juce::MidiBuffer midi;
        const auto beat = (std::int64_t) (defaultRate * 0.5);
        std::int64_t n = 0;
        float peak = 0.0f;

        for (int b = 0; b < blocksFor (4.0); ++b)
        {
            for (int i = 0; i < defaultBlock; ++i, ++n)
            {
                const auto t = (double) (n % beat) / defaultRate;
                const auto x = (float) (0.5 * std::exp (-t * 9.0) * std::sin (juce::MathConstants<double>::twoPi * 330.0 * t));
                buffer.setSample (0, i, x);
                buffer.setSample (1, i, x);
            }

            p->processBlock (buffer, midi);

            if (b > blocksFor (0.5))
                peak = juce::jmax (peak, buffer.getMagnitude (0, 0, defaultBlock));
        }

        INFO ("caractère " << mode << ", vitesse " << speed << " : crête " << peak << " (entrée 0,5)");
        CHECK (peak < 0.53f);
    }
}

TEST_CASE ("HalfTime : les cycles repartent avec la mesure", "[halftime][sync]")
{
    // 1/4 (48 ticks) : 2X -> cycle d'une demi-mesure ; 1.5X -> 72 ticks, recalage toutes les 3 mesures.
    CHECK (Halftime::unitTicksFor (96, 192) == 192.0);
    CHECK (Halftime::unitTicksFor (72, 192) == 576.0);
    CHECK (Halftime::unitTicksFor (144, 192) == 576.0);   // 1/4 en 3X
    CHECK (Halftime::unitTicksFor (12, 192) == 192.0);    // 1/16T en 1.5X
    CHECK (Halftime::unitTicksFor (2304, 192) == 2304.0); // 8 mesures en 1.5X : 12 mesures, cycle entier
    CHECK (Halftime::unitTicksFor (384 * 3, 192) == 1152.0); // 2 mesures en 3X : 6 mesures
    CHECK (Halftime::unitTicksFor (96, 144) == 288.0);    // 3/4 : 1/4 en 2X, recalage toutes les 2 mesures

    // Unités de recalage toujours un nombre entier de mesures, cycles entiers ou recoupés à la barre.
    for (const auto bar : { 144, 192 })
        for (const auto ticks : { 8, 12, 16, 24, 32, 48, 64, 96, bar, 2 * bar, 4 * bar, 8 * bar })
            for (const auto& [num, den] : { std::pair { 3, 2 }, std::pair { 2, 1 }, std::pair { 3, 1 }, std::pair { 4, 1 } })
            {
                const auto unit = Halftime::unitTicksFor ((std::int64_t) ticks * num / den, bar);
                CHECK (std::fmod (unit, (double) bar) == 0.0);
            }
}

TEST_CASE ("HalfTime : niveau, stabilité, silence après la queue, tous les caractères", "[halftime]")
{
    auto p = makeProcessor();
    const auto index = p->getRack().indexOf ("halftime");
    const auto& info = p->getRack().getModules()[(size_t) index]->getInfo();
    REQUIRE (info.modes.size() == 8);

    for (int mode = 0; mode < (int) info.modes.size(); ++mode)
    {
        auto q = makeProcessor();
        set (*q, "halftime_on", 1.0f);
        q->selectMode (index, mode);

        Source saw;
        saw.saw = true;
        Stats warm, s, tail, end;
        process (*q, &saw, blocksFor (1.0), warm);
        process (*q, &saw, blocksFor (3.0), s);
        process (*q, nullptr, blocksFor (q->getTailLengthSeconds()), tail);
        process (*q, nullptr, blocksFor (0.5), end);

        INFO (info.modes[(size_t) mode].name << " : niveau " << s.gainDb() << " dB, crête " << s.peak);
        CHECK (s.finite);
        CHECK (std::abs (s.gainDb()) < 8.0);
        CHECK (s.peak < 2.0f);
        CHECK (end.peak < 1.0e-4f);
    }
}

TEST_CASE ("HalfTime : suit l'hôte (tempo, lecture, boucle) sans clic", "[halftime][clicks]")
{
    FakePlayHead host;
    auto p = makeProcessor();
    p->setPlayHead (&host);
    set (*p, "halftime_on", 1.0f);

    Source sine;
    Stats s;
    const auto beatsPerBlock = defaultBlock / defaultRate * host.bpm / 60.0;

    process (*p, &sine, blocksFor (4.0), s, defaultBlock, [&] (int block)
    {
        host.ppq += beatsPerBlock;

        // Boucle de 4 temps toutes les ~2 s, puis changement de tempo.
        if (block % 190 == 189)
            host.ppq = 0.0;

        if (block == 250)
            host.bpm = 90.0;
    });

    CHECK (s.finite);
    CHECK (s.peak < 1.5f);

    // Changer de division recale la lecture avec un fondu, sans clic.
    bool finite = true;
    const auto ratio = transitionRatio ([] (ChrysalisProcessor& q) { set (q, "halftime_on", 1.0f); set (q, "halftime_smooth", 40.0f); },
                                        [] (ChrysalisProcessor& q) { set (q, "halftime_division", 1.0f); }, finite);  // 1/8
    CHECK (finite);
    CHECK (ratio < 6.0f);

    p->setPlayHead (nullptr);
}

TEST_CASE ("HalfTime : Engage et Fade In / Fade Out calés sur le tempo", "[halftime]")
{
    auto p = makeProcessor();
    set (*p, "halftime_on", 1.0f);
    set (*p, "halftime_fadein", 3.0f);   // 1 mesure = 2 s à 120 BPM (tempo interne)
    set (*p, "halftime_fadeout", 0.0f);  // instantané
    auto& halftime = halftimeOf (*p);

    Source saw;
    saw.saw = true;
    Stats s;
    process (*p, &saw, blocksFor (0.5), s);
    CHECK (halftime.getEngageLevel() > 0.15f);
    CHECK (halftime.getEngageLevel() < 0.35f);

    process (*p, &saw, blocksFor (2.0), s);
    CHECK (halftime.getEngageLevel() > 0.99f);

    // Désenclenché (Fade Out instantané) : le son direct revient, exactement.
    set (*p, "halftime_engage", 0.0f);
    process (*p, &saw, blocksFor (0.1), s);
    CHECK (halftime.getEngageLevel() == 0.0f);

    // Comparaison avec l'entrée retardée de la latence fixe du plugin.
    const auto latency = p->getLatencySamples();
    juce::AudioBuffer<float> buffer (2, defaultBlock);
    juce::MidiBuffer midi;
    std::vector<float> history;
    float maxError = 0.0f;

    for (int b = 0; b < 8; ++b)
    {
        saw.fill (buffer, defaultBlock);

        for (int i = 0; i < defaultBlock; ++i)
            history.push_back (buffer.getSample (0, i));

        p->processBlock (buffer, midi);

        if (b < 2)
            continue;

        for (int i = 0; i < defaultBlock; ++i)
            maxError = juce::jmax (maxError, std::abs (buffer.getSample (0, i) - history[(size_t) (b * defaultBlock + i - latency)]));
    }

    CHECK (maxError < 1.0e-4f);
}

TEST_CASE ("HalfTime : où tombe le plus gros saut quand on change de division", "[.debug]")
{
    auto p = makeProcessor();
    set (*p, "halftime_on", 1.0f);
    set (*p, "halftime_smooth", 40.0f);
    Source source;
    juce::AudioBuffer<float> buffer (2, defaultBlock);
    juce::MidiBuffer midi;
    float prev1 = 0.0f, prev2 = 0.0f, worst = 0.0f;
    int worstAt = 0;

    for (int b = 0; b < blocksFor (2.5); ++b)
    {
        if (b == blocksFor (1.5))
            set (*p, "halftime_division", 1.0f);  // 1/8

        source.fill (buffer, defaultBlock);
        p->processBlock (buffer, midi);

        for (int i = 0; i < defaultBlock; ++i)
        {
            const auto x = buffer.getSample (0, i);
            const auto curvature = std::abs (x - 2.0f * prev1 + prev2);

            if (b > blocksFor (1.0) && curvature > worst)
            {
                worst = curvature;
                worstAt = b * defaultBlock + i;
            }

            prev2 = prev1;
            prev1 = x;
        }
    }

    WARN ("pire saut " << worst << " à l'échantillon " << worstAt << " (changement à " << blocksFor (1.5) * defaultBlock
                       << ", soit " << (worstAt - blocksFor (1.5) * defaultBlock) << " après)");
}

TEST_CASE ("Tous les paramètres ont une valeur normalisée finie (bug B2)", "[state]")
{
    auto p = makeProcessor();

    for (auto* parameter : p->getParameters())
    {
        INFO (parameter->getName (64).toStdString());
        CHECK (std::isfinite (parameter->getValue()));
    }
}

TEST_CASE ("Anciens projets : HalfTime Segment / Tone convertis", "[state][halftime]")
{
    juce::ValueTree state ("CHRYSALIS");
    state.setProperty (StateIDs::version, 2, nullptr);

    auto add = [&state] (const char* id, float value)
    {
        juce::ValueTree node ("PARAM");
        node.setProperty ("id", id, nullptr);
        node.setProperty ("value", value, nullptr);
        state.appendChild (node, nullptr);
    };

    add ("halftime_on", 1.0f);
    add ("halftime_segment", 0.0f);  // 1/2 temps
    add ("halftime_tone", 0.0f);     // le plus sombre
    add ("halftime_tempo", 90.0f);

    juce::MemoryBlock block;
    juce::AudioProcessor::copyXmlToBinary (*state.createXml(), block);

    auto p = makeProcessor();
    p->setStateInformation (block.getData(), (int) block.getSize());

    CHECK ((int) p->apvts.getRawParameterValue ("halftime_division")->load() == 1);  // 1/8
    CHECK (p->apvts.getRawParameterValue ("halftime_triplet")->load() < 0.5f);
    CHECK (std::abs (p->apvts.getRawParameterValue ("halftime_highcut")->load() - 1200.0f) < 50.0f);
    CHECK (! p->apvts.state.getChildWithProperty ("id", "halftime_tempo").isValid());
}

TEST_CASE ("Anciens projets : divisions en triolet converties en division + T, même son (v11 §4)", "[state][halftime]")
{
    // Ancien état (version 3, 12 divisions) : 1/8T = index 2, 1 Bar = index 8.
    auto oldState = [] (float oldDivision)
    {
        juce::ValueTree state ("CHRYSALIS");
        state.setProperty (StateIDs::version, 3, nullptr);

        for (const auto& [id, value] : { std::pair { "halftime_on", 1.0f }, std::pair { "halftime_division", oldDivision },
                                         std::pair { "halftime_smooth", 0.0f } })
        {
            juce::ValueTree node ("PARAM");
            node.setProperty ("id", id, nullptr);
            node.setProperty ("value", value, nullptr);
            state.appendChild (node, nullptr);
        }

        juce::MemoryBlock block;
        juce::AudioProcessor::copyXmlToBinary (*state.createXml(), block);
        auto p = makeProcessor();
        p->setStateInformation (block.getData(), (int) block.getSize());
        return p;
    };

    auto division = [] (ChrysalisProcessor& p) { return (int) p.apvts.getRawParameterValue ("halftime_division")->load(); };
    auto triplet = [] (ChrysalisProcessor& p) { return p.apvts.getRawParameterValue ("halftime_triplet")->load() >= 0.5f; };

    for (const auto& [old, expectedDivision, expectedTriplet] : { std::tuple { 0.0f, 0, true }, std::tuple { 1.0f, 0, false },
                                                                  std::tuple { 2.0f, 1, true }, std::tuple { 3.0f, 1, false },
                                                                  std::tuple { 6.0f, 3, true }, std::tuple { 8.0f, 4, false },
                                                                  std::tuple { 11.0f, 7, false } })
    {
        auto p = oldState (old);
        INFO ("ancien index " << old);
        CHECK (division (*p) == expectedDivision);
        CHECK (triplet (*p) == expectedTriplet);
    }

    // Même son : l'ancien 1/8T rejoué exactement comme 1/8 + T réglé à la main.
    auto converted = oldState (2.0f);
    auto direct = makeProcessor();
    set (*direct, "halftime_on", 1.0f);
    set (*direct, "halftime_smooth", 0.0f);
    set (*direct, "halftime_division", 1.0f);
    set (*direct, "halftime_triplet", 1.0f);

    Source a, b;
    juce::AudioBuffer<float> bufferA (2, defaultBlock), bufferB (2, defaultBlock);
    juce::MidiBuffer midi;
    float worst = 0.0f;

    for (int block = 0; block < blocksFor (3.0); ++block)
    {
        a.fill (bufferA, defaultBlock);
        b.fill (bufferB, defaultBlock);
        converted->processBlock (bufferA, midi);
        direct->processBlock (bufferB, midi);

        for (int i = 0; i < defaultBlock; ++i)
            worst = juce::jmax (worst, std::abs (bufferA.getSample (0, i) - bufferB.getSample (0, i)));
    }

    CHECK (worst < 1.0e-6f);
}

TEST_CASE ("HalfTime : le T fait durer la boucle 2/3 de la division", "[halftime]")
{
    // 1/4 à 120 BPM (tempo interne) en 2X : un cycle = 2 temps = 1 s ; avec T : 2/3 s. La tête de lecture (0..1 dans
    // le segment) retombe à 0 à chaque nouveau cycle : on mesure l'écart entre deux retombées, bloc par bloc (64 éch.).
    for (const auto& [triplet, expectedCycle] : { std::pair { 0.0f, 1.0 }, std::pair { 1.0f, 2.0 / 3.0 } })
    {
        auto q = makeProcessor (defaultRate, 64);
        set (*q, "halftime_on", 1.0f);
        set (*q, "halftime_division", 2.0f);  // 1/4
        set (*q, "halftime_speed", 1.0f);     // 2X
        set (*q, "halftime_triplet", triplet);
        auto& halftime = halftimeOf (*q);

        juce::AudioBuffer<float> buffer (2, 64);
        juce::MidiBuffer midi;
        float previous = 0.0f;
        std::vector<double> restarts;

        for (int block = 0; block < (int) (4.0 * defaultRate / 64.0); ++block)
        {
            buffer.clear();
            q->processBlock (buffer, midi);
            const auto now = halftime.getPlayhead();

            if (now < previous - 0.5f)
                restarts.push_back ((double) (block + 1) * 64.0 / defaultRate);

            previous = now;
        }

        REQUIRE (restarts.size() >= 3);
        const auto cycle = restarts[2] - restarts[1];
        INFO ("T = " << triplet << " : cycle mesuré " << cycle << " s, attendu " << expectedCycle << " s");
        CHECK (std::abs (cycle - expectedCycle) < 0.01);
    }
}
