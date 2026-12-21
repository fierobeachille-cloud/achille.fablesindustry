// Q2 : chasse aux bugs et stabilité. Tests de stress (bypass en boucle, éditeur ouvert / fermé pendant la lecture,
// plusieurs instances, rechargement de l'état, changement de fréquence et de taille de bloc, mono, silence puis son)
// et entrées extrêmes (DC, bruit à 0 dBFS, 20 Hz, 20 kHz, NaN injecté), avec tous les modules allumés.

#include "helpers/AudioTestHelpers.h"
#include "PluginEditor.h"

#include <catch2/catch_test_macros.hpp>

using namespace TestAudio;

namespace
{
    void allOn (ChrysalisProcessor& p)
    {
        for (int i = 0; i < (int) p.getRack().getModules().size(); ++i)
        {
            const auto& info = p.getRack().getModules()[(size_t) i]->getInfo();
            set (p, info.onParamId, 1.0f);
            p.setModuleVisible (i, true);
        }
    }

    // Bloc d'un signal choisi (0 DC, 1 bruit blanc 0 dBFS, 2 sinus 20 Hz, 3 sinus 20 kHz, 4 accord), même sur les canaux.
    struct Generator
    {
        int kind = 4;
        double phase = 0.0, rate = defaultRate;
        juce::Random random { 99 };
        Source chord;

        void fill (juce::AudioBuffer<float>& buffer, int n)
        {
            if (kind == 4)
            {
                chord.sampleRate = rate;
                chord.fill (buffer, n);
                return;
            }

            for (int i = 0; i < n; ++i)
            {
                float v = 0.0f;

                switch (kind)
                {
                    case 0: v = 0.9f; break;
                    case 1: v = random.nextFloat() * 2.0f - 1.0f; break;
                    case 2: v = 0.9f * (float) std::sin (juce::MathConstants<double>::twoPi * phase); phase += 20.0 / rate; break;
                    default: v = 0.9f * (float) std::sin (juce::MathConstants<double>::twoPi * phase); phase += 20000.0 / rate; break;
                }

                for (int c = 0; c < buffer.getNumChannels(); ++c)
                    buffer.setSample (c, i, v);
            }
        }
    };

    struct Result
    {
        bool finite = true;
        float peak = 0.0f;
    };

    Result run (ChrysalisProcessor& p, Generator& g, int blocks, int blockSize, const std::function<void (int, juce::AudioBuffer<float>&)>& hook = {})
    {
        juce::AudioBuffer<float> buffer (p.getTotalNumOutputChannels(), blockSize);
        juce::MidiBuffer midi;
        Result r;

        for (int b = 0; b < blocks; ++b)
        {
            g.fill (buffer, blockSize);

            if (hook)
                hook (b, buffer);

            p.processBlock (buffer, midi);

            for (int c = 0; c < buffer.getNumChannels(); ++c)
                for (int i = 0; i < blockSize; ++i)
                {
                    const auto x = buffer.getSample (c, i);
                    r.finite = r.finite && std::isfinite (x);
                    r.peak = juce::jmax (r.peak, std::abs (x));
                }
        }

        return r;
    }
}

TEST_CASE ("Stress : entrées extrêmes, tous les modules allumés (DC, bruit 0 dBFS, 20 Hz, 20 kHz)", "[stress]")
{
    for (const auto kind : { 0, 1, 2, 3 })
    {
        auto p = makeProcessor();
        allOn (*p);
        Generator g;
        g.kind = kind;
        const auto r = run (*p, g, blocksFor (3.0), defaultBlock);
        INFO ("signal " << kind << " : crête " << r.peak);
        CHECK (r.finite);
        CHECK (r.peak < 4.0f);
    }
}

TEST_CASE ("Stress : un NaN dans l'entrée ne contamine jamais la sortie", "[stress][nan]")
{
    auto p = makeProcessor();
    allOn (*p);
    Generator g;
    bool finiteAfter = true;

    const auto r = run (*p, g, blocksFor (3.0), defaultBlock, [] (int block, juce::AudioBuffer<float>& buffer)
    {
        if (block == 40)
        {
            buffer.setSample (0, 10, std::numeric_limits<float>::quiet_NaN());
            buffer.setSample (1, 20, std::numeric_limits<float>::infinity());
        }
    });

    finiteAfter = r.finite;
    INFO ("crête " << r.peak);
    CHECK (finiteAfter);

    // Et le son continue (pas de silence définitif après le NaN).
    Stats s;
    Source chord;
    process (*p, &chord, blocksFor (1.0), s);
    CHECK (s.finite);
    CHECK (s.outSquares > 1.0e-3);
}

TEST_CASE ("Stress : bypass basculé à chaque bloc, puis toutes les 3 ms", "[stress]")
{
    auto p = makeProcessor();
    loadPreset (*p, "Midnight Bloom");
    Generator g;
    const auto r = run (*p, g, blocksFor (3.0), defaultBlock, [&] (int block, juce::AudioBuffer<float>&) { set (*p, ParamIDs::bypass, (float) (block % 2)); });
    CHECK (r.finite);
    CHECK (r.peak < 2.0f);

    const auto small = run (*p, g, blocksFor (1.0, defaultRate, 128), 128, [&] (int block, juce::AudioBuffer<float>&) { set (*p, ParamIDs::bypass, (float) (block % 2)); });
    CHECK (small.finite);
}

TEST_CASE ("Stress : éditeur ouvert et fermé 20 fois pendant la lecture", "[stress][ui]")
{
    auto p = makeProcessor();
    allOn (*p);
    Generator g;

    for (int i = 0; i < 20; ++i)
    {
        std::unique_ptr<juce::AudioProcessorEditor> editor (p->createEditorAndMakeActive());
        REQUIRE (editor != nullptr);
        const auto r = run (*p, g, 20, defaultBlock);
        CHECK (r.finite);

        if (auto* chrysalis = dynamic_cast<ChrysalisEditor*> (editor.get()))
            chrysalis->advanceAnimation (0.05f);

        p->editorBeingDeleted (editor.get());
    }
}

TEST_CASE ("Stress : 4 instances côte à côte donnent le même son (aucun état partagé)", "[stress]")
{
    std::vector<std::unique_ptr<ChrysalisProcessor>> instances;

    for (int i = 0; i < 4; ++i)
    {
        instances.push_back (makeProcessor());
        loadPreset (*instances.back(), "Echo Lily");
    }

    std::vector<std::vector<float>> outputs (4);
    juce::AudioBuffer<float> buffer (2, defaultBlock);
    juce::MidiBuffer midi;

    for (int b = 0; b < blocksFor (2.0); ++b)
        for (int k = 0; k < 4; ++k)  // entrelacées, comme dans un hôte
        {
            Source chord;
            chord.phase[0] = 0.001 * b;  // même entrée pour toutes (fonction du bloc seulement)
            chord.fill (buffer, defaultBlock);
            instances[(size_t) k]->processBlock (buffer, midi);

            for (int i = 0; i < defaultBlock; ++i)
                outputs[(size_t) k].push_back (buffer.getSample (0, i));
        }

    for (int k = 1; k < 4; ++k)
        CHECK (outputs[(size_t) k] == outputs[0]);
}

TEST_CASE ("Stress : état rechargé toutes les 10 ms pendant la lecture", "[stress][state]")
{
    auto p = makeProcessor();
    loadPreset (*p, "Frost Camellia");
    juce::MemoryBlock state;
    p->getStateInformation (state);
    Generator g;

    const auto r = run (*p, g, blocksFor (3.0), defaultBlock, [&] (int block, juce::AudioBuffer<float>&)
    {
        if (block % 2 == 0)
            p->setStateInformation (state.getData(), (int) state.getSize());
    });

    CHECK (r.finite);
    CHECK (r.peak < 2.0f);
}

TEST_CASE ("Stress : fréquence d'échantillonnage et taille de bloc changées en route, mono, silence puis son", "[stress]")
{
    auto p = makeProcessor();
    allOn (*p);
    Generator g;

    for (const auto& [rate, block] : { std::pair { 44100.0, 64 }, std::pair { 96000.0, 512 }, std::pair { 48000.0, 1 },
                                       std::pair { 192000.0, 2048 }, std::pair { 22050.0, 33 } })
    {
        p->releaseResources();
        p->setRateAndBufferSizeDetails (rate, block);
        p->prepareToPlay (rate, block);
        g.rate = rate;
        const auto r = run (*p, g, juce::jmax (4, (int) (0.5 * rate / block)), block);
        INFO (rate << " Hz, blocs de " << block);
        CHECK (r.finite);
        CHECK (r.peak < 4.0f);
    }

    // Mono : un seul canal en entrée et en sortie.
    auto mono = std::make_unique<ChrysalisProcessor>();
    juce::AudioProcessor::BusesLayout layout;
    layout.inputBuses.add (juce::AudioChannelSet::mono());
    layout.outputBuses.add (juce::AudioChannelSet::mono());
    REQUIRE (mono->setBusesLayout (layout));
    mono->setRateAndBufferSizeDetails (defaultRate, defaultBlock);
    mono->prepareToPlay (defaultRate, defaultBlock);
    allOn (*mono);
    Generator gm;
    const auto rm = run (*mono, gm, blocksFor (2.0), defaultBlock);
    CHECK (rm.finite);
    CHECK (rm.peak < 4.0f);

    // Silence (l'hôte met le plugin en veille) puis son : rien de bloqué, pas d'explosion.
    auto q = makeProcessor();
    loadPreset (*q, "Midnight Bloom");
    Stats quiet, loud;
    process (*q, nullptr, blocksFor (5.0), quiet);
    Source chord;
    process (*q, &chord, blocksFor (1.0), loud);
    CHECK (quiet.peak < 1.0e-4f);
    CHECK (loud.finite);
    CHECK (loud.outSquares > 1.0e-3);
}
