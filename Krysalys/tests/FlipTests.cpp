// v15 FLIP : chaque preset FLIP transforme vraiment la mélodie (différence mesurable avec l'entrée), sans NaN, sans
// silence, crête sous -1 dBFS ; les flèches parcourent FLIP d'abord. Rendus à écouter sans FL :
//   Tests.exe "[.flip-render]"   -> docs/audit/flip/*.wav (10 s) et tests/fixtures/flip-melodie.wav

#include "helpers/AudioTestHelpers.h"

#include <catch2/catch_test_macros.hpp>
#include <juce_audio_formats/juce_audio_formats.h>

#include <iostream>
#include <set>

using namespace TestAudio;

namespace
{
    struct Host : juce::AudioPlayHead
    {
        double bpm = 120.0, ppq = 0.0;

        juce::Optional<PositionInfo> getPosition() const override
        {
            PositionInfo info;
            info.setBpm (bpm);
            info.setPpqPosition (ppq);
            info.setIsPlaying (true);
            info.setTimeSignature (juce::AudioPlayHead::TimeSignature { 4, 4 });
            return info;
        }
    };

    // Mélodie de référence (4 mesures à 120 BPM, en boucle) : deux notes tenues d'une mesure (Do, La grave), puis un
    // arpège en croches (Do Mi Sol Do aigu...). Dents de scie adoucies, enveloppe à chaque note.
    float melody (int n)
    {
        const auto beat = (double) n / defaultRate * 2.0;  // noires à 120 BPM
        const auto inLoop = std::fmod (beat, 16.0);
        double freq = 261.63, start = 0.0, length = 4.0;

        if (inLoop < 4.0)       { freq = 261.63; start = 0.0; }
        else if (inLoop < 8.0)  { freq = 220.0;  start = 4.0; }
        else
        {
            const double arp[] { 261.63, 329.63, 392.0, 523.25, 392.0, 329.63, 261.63, 196.0 };
            const auto index = (int) ((inLoop - 8.0) * 2.0);
            freq = arp[index % 8];
            start = 8.0 + index * 0.5;
            length = 0.5;
        }

        const auto t = (inLoop - start) / 2.0;            // secondes depuis le début de la note
        const auto noteLength = length / 2.0;
        const auto attack = juce::jmin (1.0, t / 0.01), release = juce::jmin (1.0, (noteLength - t) / 0.03);
        const auto env = juce::jmax (0.0, juce::jmin (attack, release));
        const auto phase = std::fmod ((double) n * freq / defaultRate, 1.0);
        const auto saw = 2.0 * phase - 1.0;
        const auto sine = std::sin (juce::MathConstants<double>::twoPi * phase);
        return (float) (0.3 * env * (0.6 * saw + 0.4 * sine));
    }

    // Rendu stéréo de la mélodie à travers le preset (10 s), latence retirée.
    juce::AudioBuffer<float> render (const juce::String& preset, double seconds = 10.0)
    {
        auto p = makeProcessor();
        loadPreset (*p, preset);
        Host host;
        p->setPlayHead (&host);
        const auto total = (int) (seconds * defaultRate);
        const auto latency = p->getLatencySamples();
        juce::AudioBuffer<float> out (2, total);
        juce::AudioBuffer<float> buffer (2, defaultBlock);
        juce::MidiBuffer midi;
        int written = -latency;

        for (int start = 0; written < total; start += defaultBlock)
        {
            for (int i = 0; i < defaultBlock; ++i)
            {
                const auto v = start + i < total ? melody (start + i) : 0.0f;
                buffer.setSample (0, i, v);
                buffer.setSample (1, i, v);
            }

            p->processBlock (buffer, midi);
            host.ppq += defaultBlock / defaultRate * host.bpm / 60.0;

            for (int i = 0; i < defaultBlock; ++i, ++written)
                if (juce::isPositiveAndBelow (written, total))
                    for (int c = 0; c < 2; ++c)
                        out.setSample (c, written, buffer.getSample (c, i));
        }

        p->setPlayHead (nullptr);
        return out;
    }

    // Centre de gravité du spectre (Hz), moyenne de fenêtres de 4096.
    double centroid (const float* s, int length)
    {
        constexpr int order = 12, size = 1 << order;
        juce::dsp::FFT fft (order);
        std::vector<float> buffer ((size_t) (2 * size));
        double weighted = 0.0, total = 0.0;

        for (int start = 0; start + size <= length; start += size / 2)
        {
            for (int i = 0; i < size; ++i)
                buffer[(size_t) i] = s[start + i] * (0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) i / (float) size));

            std::fill (buffer.begin() + size, buffer.end(), 0.0f);
            fft.performFrequencyOnlyForwardTransform (buffer.data());

            for (int k = 1; k < size / 2; ++k)
            {
                const auto power = (double) buffer[(size_t) k] * buffer[(size_t) k];
                weighted += power * k * defaultRate / size;
                total += power;
            }
        }

        return total > 0.0 ? weighted / total : 0.0;
    }

    double correlation (const float* a, const float* b, int length)
    {
        double ab = 0.0, aa = 0.0, bb = 0.0;

        for (int i = 0; i < length; ++i)
        {
            ab += (double) a[i] * b[i];
            aa += (double) a[i] * a[i];
            bb += (double) b[i] * b[i];
        }

        return ab / std::sqrt (aa * bb + 1.0e-30);
    }

    juce::StringArray flipPresets()
    {
        auto p = makeProcessor();
        juce::StringArray names;

        for (int i = 0; i < p->getPresets().getNumPresets(); ++i)
            if (p->getPresets().isFlip (i))
                names.add (p->getPresets().getName (i));

        return names;
    }
}

TEST_CASE ("FLIP : chaque preset transforme vraiment la mélodie, proprement", "[flip]")
{
    const auto names = flipPresets();
    REQUIRE (names.size() >= 10);

    const auto total = (int) (10.0 * defaultRate);
    std::vector<float> input ((size_t) total);

    for (int n = 0; n < total; ++n)
        input[(size_t) n] = melody (n);

    const auto from = (int) (2.0 * defaultRate), length = total - from;
    const auto inCentroid = centroid (input.data() + from, length);

    for (const auto& name : names)
    {
        const auto out = render (name);
        const auto* left = out.getReadPointer (0);
        bool finite = true;
        float peak = 0.0f;
        double energy = 0.0;

        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < total; ++i)
            {
                const auto v = out.getSample (c, i);
                finite = finite && std::isfinite (v);
                peak = juce::jmax (peak, std::abs (v));
                energy += (double) v * v;
            }

        const auto rmsDb = 10.0 * std::log10 (energy / (2.0 * total) + 1.0e-30);
        const auto shift = std::log2 (juce::jmax (1.0, centroid (left + from, length)) / juce::jmax (1.0, inCentroid));
        const auto corr = correlation (left + from, input.data() + from, length);

        INFO (name << " : crête " << juce::Decibels::gainToDecibels (peak) << " dBFS, niveau " << rmsDb << " dB, couleur "
                   << shift << " oct., corrélation à l'entrée " << corr);
        CHECK (finite);
        CHECK (rmsDb > -40.0);                       // jamais muet
        CHECK (peak < juce::Decibels::decibelsToGain (-1.0f));
        // « Wow » : couleur déplacée de plus de 0,3 octave, ou au moins 44 % de l'énergie de sortie qui est du son nouveau
        // (1 - corrélation² : la part qui n'est pas l'entrée, même pour un halo ajouté par-dessus le son d'origine).
        CHECK ((std::abs (shift) > 0.3 || corr < 0.75));
    }
}

TEST_CASE ("FLIP : les flèches parcourent les presets FLIP d'abord", "[flip]")
{
    auto p = makeProcessor();
    auto& presets = p->getPresets();
    std::vector<int> flips;

    for (int i = 0; i < presets.getNumPresets(); ++i)
        if (presets.isFlip (i))
            flips.push_back (i);

    REQUIRE (flips.size() >= 2);
    CHECK (presets.browseStep (flips[0], 1) == flips[1]);
    CHECK (presets.browseStep (flips.back(), 1) == 0);        // après le dernier FLIP : Init, puis le reste
    CHECK (presets.browseStep (0, -1) == flips.back());
    CHECK (presets.browseStep (flips[0], -1) != flips[0]);   // en boucle, sans s'arrêter

    // Tous les presets sont atteints une fois et une seule.
    std::set<int> seen;
    auto at = flips[0];

    for (int k = 0; k < presets.getNumPresets(); ++k)
    {
        seen.insert (at);
        at = presets.browseStep (at, 1);
    }

    CHECK ((int) seen.size() == presets.getNumPresets());
    CHECK (at == flips[0]);
}

TEST_CASE ("FLIP : rendus WAV avant / après", "[.flip-render]")
{
    const auto root = juce::File (__FILE__).getParentDirectory().getParentDirectory();
    const auto folder = root.getChildFile ("docs/audit/flip");
    folder.createDirectory();

    auto write = [] (const juce::File& file, const juce::AudioBuffer<float>& audio)
    {
        file.deleteFile();
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::AudioFormatWriter> writer (wav.createWriterFor (new juce::FileOutputStream (file), defaultRate,
                                                                              (unsigned int) audio.getNumChannels(), 16, {}, 0));
        REQUIRE (writer != nullptr);
        writer->writeFromAudioSampleBuffer (audio, 0, audio.getNumSamples());
    };

    const auto total = (int) (10.0 * defaultRate);
    juce::AudioBuffer<float> before (2, total);

    for (int n = 0; n < total; ++n)
        before.setSample (0, n, melody (n)), before.setSample (1, n, melody (n));

    write (folder.getChildFile ("00 - melodie (avant).wav"), before);
    write (root.getChildFile ("tests/fixtures/flip-melodie.wav"), before);

    int index = 1;

    for (const auto& name : flipPresets())
        write (folder.getChildFile (juce::String (index++).paddedLeft ('0', 2) + " - " + name + ".wav"), render (name));

    WARN ("Rendus : " << folder.getFullPathName().toStdString());
}

// Mesure de tous les presets (tableau Markdown sur la sortie) : niveau de la mélodie contre l'entrée, sinus, scie, crête.
TEST_CASE ("Niveaux de tous les presets", "[.audit-levels]")
{
    auto reference = makeProcessor();
    auto& presets = reference->getPresets();
    constexpr double seconds = 8.0;
    const auto total = (int) (seconds * defaultRate);
    double in = 0.0;

    for (int i = 0; i < total; ++i)
        in += (double) melody (i) * melody (i);

    std::cout << "| Preset | Mélodie (dB) | Sinus (dB) | Scie (dB) | Crête |\n|---|---|---|---|---|\n";

    for (int i = 0; i < presets.getNumPresets(); ++i)
    {
        const auto name = presets.getName (i);
        const auto out = render (name, seconds);
        double power = 0.0;

        for (int c = 0; c < 2; ++c)
            for (int n = 0; n < total; ++n)
                power += 0.5 * out.getSample (c, n) * out.getSample (c, n);

        auto p = makeProcessor();
        loadPreset (*p, name);
        Source sine, saw;
        saw.saw = true;
        Stats a, b;
        process (*p, &sine, blocksFor (2.0), a);
        process (*p, &saw, blocksFor (2.0), b);
        std::cout << "| " << name << " | " << juce::String (10.0 * std::log10 (power / in + 1.0e-12), 1) << " | "
                  << juce::String (a.gainDb(), 1) << " | " << juce::String (b.gainDb(), 1) << " | "
                  << juce::String (out.getMagnitude (0, total), 2) << " |\n";
    }
}
