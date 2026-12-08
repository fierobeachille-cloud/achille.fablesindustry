#pragma once

#include "dsp/EffectModule.h"

#include <memory>
#include <utility>
#include <vector>

// Hôte interne d'un module DSP de Chrysalis.
//
// Les modules de Chrysalis lisent leurs réglages dans un AudioProcessorValueTreeState (pointeurs atomiques obtenus par
// getRawParameterValue). Dans PARALLEL, ces réglages détaillés ne sont PAS des paramètres de l'hôte (brief §1 : aucun
// panneau Advanced) : chaque module reçoit son propre arbre de paramètres, privé, porté par un processeur fantôme que le
// DAW ne voit jamais. Le rack écrit les valeurs réelles (ms, Hz, %) dans ces atomiques depuis le thread audio (store
// relaxed : ni lock, ni allocation) ; c'est exactement ce que lit le module.
//
// Un hôte par instance : deux Pitch Shift (mode BOTH) ont les mêmes identifiants de paramètres, sans conflit.
class ModuleHost
{
public:
    using Param = std::atomic<float>*;

    explicit ModuleHost (std::unique_ptr<EffectModule> moduleToHost)
        : module (std::move (moduleToHost))
    {
        juce::AudioProcessorValueTreeState::ParameterLayout layout;
        module->addParameters (layout);
        state = std::make_unique<juce::AudioProcessorValueTreeState> (phantom, nullptr, "ChrysalisModule", std::move (layout));
        module->attach (*state);

        // Toujours allumé, 100 % wet : PARALLEL somme lui-même les branches (sortie AUX sans dry, brief §1).
        param ("on")->store (1.0f);
        param ("mix")->store (100.0f);

        // Macro au neutre (réglages tels quels) ; modèle Amount : 100 % = réglages tels quels.
        if (module->getInfo().amountModel)
            param ("macro")->store (100.0f);
        else if (module->getInfo().macroParamId.isNotEmpty())
            param ("macro")->store (50.0f);
    }

    EffectModule& get() noexcept { return *module; }
    const ModuleInfo& info() const noexcept { return module->getInfo(); }

    // Pointeur vers un réglage du module (id sans préfixe). Message thread, à la construction ; le pointeur est ensuite
    // écrit / lu sans lock depuis le thread audio. Un réglage absent veut dire que Chrysalis a changé : on s'arrête net
    // en debug, et on renvoie un atomique muet en release (jamais de pointeur nul).
    Param param (const juce::String& suffix)
    {
        if (auto* raw = state->getRawParameterValue (module->paramId (suffix)))
            return raw;

        jassertfalse;
        return &dummy;
    }

    bool has (const juce::String& suffix) const { return state->getParameter (module->paramId (suffix)) != nullptr; }

    // Mini-preset d'un mode de Chrysalis (ses réglages tels que Chrysalis les déclare), sans le Mix. Message thread.
    struct Preset
    {
        std::vector<std::pair<Param, float>> values;

        void apply() const noexcept
        {
            for (const auto& [p, v] : values)
                p->store (v, std::memory_order_relaxed);
        }
    };

    Preset chrysalisMode (const juce::String& modeName)
    {
        Preset preset;

        for (const auto& mode : module->getInfo().modes)
            if (mode.name == modeName)
            {
                for (const auto& [suffix, value] : mode.values)
                    if (suffix != "mix")
                        preset.values.push_back ({ param (suffix), value });

                return preset;
            }

        jassertfalse;  // mode absent de Chrysalis
        return preset;
    }

    // Pose aussi le mode lui-même (certains modules lisent leur réglage « mode »).
    void selectChrysalisModeIndex (const juce::String& modeName)
    {
        const auto& modes = module->getInfo().modes;

        for (size_t i = 0; i < modes.size(); ++i)
            if (modes[i].name == modeName && module->getInfo().modeParamId.isNotEmpty())
                param ("mode")->store ((float) i);
    }

private:
    // Processeur fantôme : il ne sert qu'à porter l'arbre de paramètres du module. Jamais exposé, jamais traité.
    struct Phantom : public juce::AudioProcessor
    {
        const juce::String getName() const override { return "ChrysalisModuleHost"; }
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

    std::unique_ptr<EffectModule> module;
    Phantom phantom;
    std::unique_ptr<juce::AudioProcessorValueTreeState> state;
    std::atomic<float> dummy { 0.0f };
};
