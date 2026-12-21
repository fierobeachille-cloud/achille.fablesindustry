// v13 P1 : modèle « Amount » commun. Avec un module de test (le wet est l'entrée inversée) : Amount 0 % = sortie sèche
// au bit près ; 100 % = le Mix des réglages avancés ; les réglages avancés ne bougent jamais avec Amount ; Output du
// module ; balayage rapide d'Amount sans clic ; Amount 100 % par défaut.

#include "helpers/AudioTestHelpers.h"

#include <catch2/catch_test_macros.hpp>

namespace
{
    // Un module minimal : wet = -entrée (facile à reconnaître), un réglage « depth » qui ne doit jamais bouger.
    struct InvertModule : EffectModule
    {
        InvertModule() : EffectModule ("inv", "Invert", juce::Colours::white)
        {
            declareMacro ("Amount");
            declareAmountModel();
        }

        void addModuleParameters (juce::AudioProcessorParameterGroup& group) override { addKnob (group, "depth", "Depth", 40.0f); }
        void attachModule (juce::AudioProcessorValueTreeState&) override {}
        void prepareModule (const juce::dsp::ProcessSpec&) override {}
        void resetModule() noexcept override {}

        void processWet (juce::dsp::AudioBlock<float> block) noexcept override { block.multiplyBy (-1.0f); }
        float getDefaultMix() const noexcept override { return 100.0f; }
    };

    struct Host : juce::AudioProcessor
    {
        Host() : juce::AudioProcessor (BusesProperties()) {}
        const juce::String getName() const override { return "host"; }
        void prepareToPlay (double, int) override {}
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
    };

    struct Rig
    {
        Host host;
        InvertModule module;
        std::unique_ptr<juce::AudioProcessorValueTreeState> apvts;
        int position = 0;  // échantillon suivant de l'entrée (continue d'un appel à l'autre)

        Rig()
        {
            juce::AudioProcessorValueTreeState::ParameterLayout layout;
            module.addParameters (layout);
            apvts = std::make_unique<juce::AudioProcessorValueTreeState> (host, nullptr, "State", std::move (layout));
            module.attach (*apvts);
            module.prepare ({ 48000.0, 256, 2 });
        }

        void set (const char* id, float value)
        {
            auto* p = apvts->getParameter (id);
            p->setValueNotifyingHost (p->convertTo0to1 (value));
        }

        // Une sinusoïde à travers le module ; renvoie la sortie gauche des derniers blocs.
        std::vector<float> run (int blocks)
        {
            juce::AudioBuffer<float> buffer (2, 256);
            std::vector<float> out;

            for (int b = 0; b < blocks; ++b)
            {
                for (int i = 0; i < 256; ++i)
                {
                    const auto v = 0.5f * (float) std::sin (0.05 * (double) (position + i));
                    buffer.setSample (0, i, v);
                    buffer.setSample (1, i, v);
                }

                module.process (juce::dsp::AudioBlock<float> (buffer));
                position += 256;

                for (int i = 0; i < 256; ++i)
                    out.push_back (buffer.getSample (0, i));
            }

            return out;
        }
    };

    float input (int n) { return 0.5f * (float) std::sin (0.05 * (double) n); }
}

TEST_CASE ("Modèle Amount : 0 % = sec exact, 100 % = Mix avancé, avancé jamais modifié, Output", "[amount]")
{
    Rig rig;
    CHECK (rig.apvts->getRawParameterValue ("inv_macro")->load() == 100.0f);  // défaut : réglages avancés tels quels
    CHECK (rig.apvts->getParameter ("inv_output") != nullptr);
    rig.set ("inv_on", 1.0f);

    // Amount 0 % : la sortie est l'entrée, au bit près (après le fondu d'allumage).
    rig.set ("inv_macro", 0.0f);
    rig.module.reset();
    auto start = rig.position;
    auto out = rig.run (40);
    bool exact = true;

    for (int n = 4096; n < (int) out.size(); ++n)
        exact = exact && out[(size_t) n] == input (start + n);

    CHECK (exact);

    // Amount 100 %, Mix 100 % : le wet seul (entrée inversée).
    rig.set ("inv_macro", 100.0f);
    out = rig.run (40);
    CHECK (std::abs (out.back() + input (rig.position - 1)) < 1.0e-5f);

    // Bouger Amount ne touche pas aux réglages avancés.
    rig.set ("inv_depth", 63.0f);
    rig.set ("inv_mix", 70.0f);

    for (const auto amount : { 0.0f, 25.0f, 80.0f, 100.0f })
    {
        rig.set ("inv_macro", amount);
        rig.run (2);
        CHECK (rig.apvts->getRawParameterValue ("inv_depth")->load() == 63.0f);
        CHECK (rig.apvts->getRawParameterValue ("inv_mix")->load() == 70.0f);
    }

    // Output -6 dB : moitié de l'amplitude (Amount 0 % : le son sec, atténué).
    rig.set ("inv_macro", 0.0f);
    rig.set ("inv_output", -6.0f);  // pas de 0,1 dB
    out = rig.run (40);
    CHECK (std::abs (out.back() - juce::Decibels::decibelsToGain (-6.0f) * input (rig.position - 1)) < 1.0e-5f);
}

TEST_CASE ("Modèle Amount : balayage rapide d'Amount sans clic", "[amount][clicks]")
{
    Rig rig;
    rig.set ("inv_on", 1.0f);
    rig.module.reset();
    std::vector<float> out;

    for (int b = 0; b < 200; ++b)
    {
        rig.set ("inv_macro", (b / 5) % 2 == 0 ? 0.0f : 100.0f);  // saute de 0 à 100 % toutes les 5 blocs
        const auto part = rig.run (1);
        out.insert (out.end(), part.begin(), part.end());
    }

    float maxStep = 0.0f;

    for (size_t i = 1; i < out.size(); ++i)
        maxStep = juce::jmax (maxStep, std::abs (out[i] - out[i - 1]));

    // La sinusoïde bouge d'au plus 0,025 par échantillon ; passer du sec à l'inversé en 30 ms reste bien en dessous d'un saut.
    INFO ("plus grand pas " << maxStep);
    CHECK (maxStep < 0.05f);
}
