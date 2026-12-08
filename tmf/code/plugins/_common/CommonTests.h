#pragma once

// Tests communs aux 16 plugins seuls. Chaque plugin les inclut dans tests/<Nom>Tests.cpp avec MIX_COMMON_TESTS.
//  - Amount 0 % = sortie sèche exacte, dans chaque preset ;
//  - à Amount 100 %, chaque preset sonne exactement comme le module de Chrysalis seul (mêmes réglages) ;
//  - presets = modes du module, dans l'ordre attendu ; valeurs finies ; état restauré ; fenêtre ouverte.
// Un faux hôte joue à 120 BPM en 4/4 : les effets calés sur le tempo travaillent vraiment.

#include "SingleTestUtils.h"
#include "single/SingleProcessor.h"

#include <catch2/catch_test_macros.hpp>

namespace MixTest
{
    constexpr double rate = 48000.0;
    constexpr int block = 512;

    // Hôte qui joue, 120 BPM, 4/4, position qui avance avec les blocs.
    struct PlayingHead : juce::AudioPlayHead
    {
        juce::int64 samples = 0;

        juce::Optional<PositionInfo> getPosition() const override
        {
            PositionInfo info;
            info.setBpm (120.0);
            info.setIsPlaying (true);
            info.setTimeSignature (TimeSignature { 4, 4 });
            info.setTimeInSamples (samples);
            info.setPpqPosition ((double) samples / rate * 2.0);
            return info;
        }
    };

    // Processeur minimal qui héberge un module de Chrysalis seul, comme le rack de Chrysalis le fait.
    struct BareHost : juce::AudioProcessor
    {
        explicit BareHost (std::unique_ptr<EffectModule> m)
            : module (std::move (m)), state (*this, nullptr, "STATE", layoutFor (*module))
        {
            module->attach (state);
        }

        static juce::AudioProcessorValueTreeState::ParameterLayout layoutFor (EffectModule& m)
        {
            juce::AudioProcessorValueTreeState::ParameterLayout layout;
            m.addParameters (layout);
            return layout;
        }

        void set (const juce::String& id, float value)
        {
            if (auto* p = state.getParameter (id))
                p->setValueNotifyingHost (p->convertTo0to1 (value));
        }

        const juce::String getName() const override { return "Bare"; }
        void prepareToPlay (double sr, int bs) override { module->prepare ({ sr, (juce::uint32) bs, 2 }); }
        void releaseResources() override {}
        void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override {}
        double getTailLengthSeconds() const override { return 0.0; }
        bool acceptsMidi() const override { return false; }
        bool producesMidi() const override { return false; }
        juce::AudioProcessorEditor* createEditor() override { return nullptr; }
        bool hasEditor() const override { return false; }
        int getNumPrograms() override { return 1; }
        int getCurrentProgram() override { return 0; }
        void setCurrentProgram (int) override {}
        const juce::String getProgramName (int) override { return {}; }
        void changeProgramName (int, const juce::String&) override {}
        void getStateInformation (juce::MemoryBlock&) override {}
        void setStateInformation (const void*, int) override {}

        std::unique_ptr<EffectModule> module;
        juce::AudioProcessorValueTreeState state;
    };

    // Signal de test : bruit + sinus grave et coups réguliers (les effets à tranches et à enveloppe ont de la matière).
    inline juce::AudioBuffer<float> material (int numSamples, int seed = 1)
    {
        auto b = SingleTest::noise (numSamples, seed);
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < numSamples; ++i)
            {
                const auto t = i / rate;
                const auto hit = std::exp (-std::fmod (t, 0.25) * 30.0);
                b.setSample (ch, i, 0.5f * b.getSample (ch, i) * (float) hit
                                      + 0.3f * (float) std::sin (juce::MathConstants<double>::twoPi * 110.0 * t));
            }
        return b;
    }

    inline std::unique_ptr<SingleProcessor> make (const std::function<SingleSpec()>& makeSpec, int mode, float amountPercent,
                                                  PlayingHead* head)
    {
        auto p = std::make_unique<SingleProcessor> (makeSpec());
        p->selectMode (mode);
        SingleTest::setParam (*p, p->getAmountParamId(), amountPercent);  // avant prepareToPlay : pas de rampe
        p->setPlayHead (head);
        p->setPlayConfigDetails (2, 2, rate, block);
        p->prepareToPlay (rate, block);
        return p;
    }

    // Traite par blocs en faisant avancer la position du faux hôte.
    inline void run (juce::AudioProcessor& p, juce::AudioBuffer<float>& b, PlayingHead& head)
    {
        juce::MidiBuffer midi;
        for (int start = 0; start < b.getNumSamples(); start += block)
        {
            const auto n = juce::jmin (block, b.getNumSamples() - start);
            juce::AudioBuffer<float> view (b.getArrayOfWritePointers(), b.getNumChannels(), start, n);
            p.processBlock (view, midi);
            head.samples += n;
        }
    }

    // Module seul, réglé comme Chrysalis : allumé, mode posé, macro au neutre (50 %) ou Amount 100 % (modèle Amount).
    using ModuleFactory = std::function<std::unique_ptr<EffectModule>()>;

    // reference : module de Chrysalis d'origine, quand le plugin en utilise une version enrichie (options en plus).
    inline juce::AudioBuffer<float> runBare (const std::function<SingleSpec()>& makeSpec, int mode, const juce::AudioBuffer<float>& input,
                                             const ModuleFactory& reference = {})
    {
        BareHost host (reference ? reference() : makeSpec().createModule());
        const auto& info = host.module->getInfo();
        host.set (info.onParamId, 1.0f);
        host.set (info.modeParamId, (float) mode);
        for (const auto& [suffix, value] : info.modes[(size_t) mode].values)
            host.set (host.module->paramId (suffix), value);
        if (info.macroParamId.isNotEmpty())
            host.set (info.macroParamId, info.amountModel ? 100.0f : 50.0f);

        host.prepareToPlay (rate, block);
        PlayingHead head;
        auto b = input;
        for (int start = 0; start < b.getNumSamples(); start += block)
        {
            const auto n = juce::jmin (block, b.getNumSamples() - start);
            host.module->setTransport (readTransport (&head));
            juce::dsp::AudioBlock<float> view (b.getArrayOfWritePointers(), 2, (size_t) start, (size_t) n);
            host.module->process (view);
            head.samples += n;
        }
        return b;
    }

    // Si la variable d'environnement MIX_SNAPSHOT_DIR est posée, la fenêtre est enregistrée en PNG (relecture visuelle).
    inline void saveSnapshot (juce::AudioProcessorEditor& e, const juce::String& name)
    {
        const auto dir = juce::SystemStats::getEnvironmentVariable ("MIX_SNAPSHOT_DIR", {});
        if (dir.isEmpty())
            return;
        auto img = e.createComponentSnapshot (e.getLocalBounds(), true, 1.0f);
        juce::File file (juce::File (dir).getChildFile (name + ".png"));
        file.deleteFile();
        juce::FileOutputStream out (file);
        if (out.openedOk())
            juce::PNGImageFormat().writeImageToStream (img, out);
    }

    inline void commonTests (const std::function<SingleSpec()>& makeSpec, const juce::StringArray& expectedModes,
                             const ModuleFactory& reference = {})
    {
        const auto seconds = 3;
        const auto input = material ((int) rate * seconds);

        SECTION ("presets = modes du module")
        {
            SingleProcessor p (makeSpec());
            REQUIRE (p.getNumModes() == expectedModes.size());
            for (int i = 0; i < expectedModes.size(); ++i)
                CHECK (p.getProgramName (i) == expectedModes[i]);
        }

        SECTION ("Amount 0 % = sec exact, dans chaque preset")
        {
            for (int mode = 0; mode < expectedModes.size(); ++mode)
            {
                PlayingHead head;
                auto p = make (makeSpec, mode, 0.0f, &head);
                auto out = input;
                run (*p, out, head);
                INFO ("preset " << expectedModes[mode]);
                CHECK (SingleTest::maxAbsDiff (input, out, p->getLatencySamples()) < 1.0e-6f);
            }
        }

        SECTION ("Amount 100 % = module de Chrysalis à l'identique, valeurs finies")
        {
            float largestChange = 0.0f;  // l'effet doit vraiment changer le son (au moins un preset)

            for (int mode = 0; mode < expectedModes.size(); ++mode)
            {
                PlayingHead head;
                auto p = make (makeSpec, mode, 100.0f, &head);
                auto out = input;
                run (*p, out, head);
                const auto expected = runBare (makeSpec, mode, input, reference);
                INFO ("preset " << expectedModes[mode]);
                CHECK (SingleTest::allFinite (out));
                CHECK (SingleTest::maxAbsDiff (expected, out) < 1.0e-6f);
                largestChange = juce::jmax (largestChange, SingleTest::maxAbsDiff (input, out, p->getLatencySamples()));
            }

            CHECK (largestChange > 0.01f);
        }

        SECTION ("état restauré (preset et réglages)")
        {
            SingleProcessor p (makeSpec());
            const auto last = expectedModes.size() - 1;
            p.selectMode (last);
            SingleTest::setParam (p, p.getAmountParamId(), 37.0f);
            juce::MemoryBlock data;
            p.getStateInformation (data);
            SingleProcessor q (makeSpec());
            q.setStateInformation (data.getData(), (int) data.getSize());
            CHECK (q.getModeIndex() == last);
            CHECK (std::abs (q.getState().getRawParameterValue (q.getAmountParamId())->load() - 37.0f) < 0.1f);
        }

        SECTION ("la fenêtre s'ouvre et se dessine, de 75 à 200 %")
        {
            SingleProcessor p (makeSpec());
            std::unique_ptr<juce::AudioProcessorEditor> e (p.createEditor());
            REQUIRE (e != nullptr);
            for (auto scale : { 0.75f, 1.0f, 2.0f })
            {
                e->setSize (juce::roundToInt (380 * scale), juce::roundToInt (560 * scale));
                auto img = e->createComponentSnapshot (e->getLocalBounds());
                CHECK (img.getWidth() == e->getWidth());
            }
            e->setSize (380, 560);
            saveSnapshot (*e, p.getName().removeCharacters (" "));
        }
    }
}

// Dans tests/<Nom>Tests.cpp : MIX_COMMON_TESTS ("Chorus", makeSpec, { "Classic", "Wide", "Ensemble" })
#define MIX_COMMON_TESTS(pluginName, makeSpecFn, ...)                                    \
    TEST_CASE (pluginName " : socle (sec exact, identique à Chrysalis, presets, état, UI)", "[common]") \
    {                                                                                    \
        MixTest::commonTests (makeSpecFn, juce::StringArray (__VA_ARGS__));             \
    }

// Variante pour un plugin dont le module enrichit celui de Chrysalis : refFn crée le module d'origine.
#define MIX_COMMON_TESTS_REF(pluginName, makeSpecFn, refFn, ...)                         \
    TEST_CASE (pluginName " : socle (sec exact, identique à Chrysalis, presets, état, UI)", "[common]") \
    {                                                                                    \
        MixTest::commonTests (makeSpecFn, juce::StringArray (__VA_ARGS__), refFn);      \
    }
