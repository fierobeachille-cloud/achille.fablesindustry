#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include "dsp/EffectModule.h"

// Plugin seul générique : un module de Chrysalis (EffectModule), toujours allumé, ses modes servent de presets
// (gros nom au centre), sa macro Amount est le grand bouton. Le plugin décrit seulement ce qui lui est propre
// dans une SingleSpec (voir READY.md).
class SingleProcessor;

struct SingleSpec
{
    juce::String name;                                                  // nom affiché (ex. « Chorus »)
    std::function<std::unique_ptr<EffectModule>()> createModule;        // le module de Chrysalis
    juce::StringArray sideControls;                                     // 2 suffixes de paramètres autour du grand bouton
    // Dessin central (facultatif) : sinon, un tracé du niveau de sortie.
    std::function<std::unique_ptr<juce::Component> (SingleProcessor&)> createVisual;
    int editorWidth = 380, editorHeight = 560;
    // Nom du grand bouton (ex. « Drive », « Depth »). Vide : nom de la macro du module (« Amount »).
    juce::String bigKnobLabel;
};

class SingleProcessor : public juce::AudioProcessor
{
public:
    explicit SingleProcessor (SingleSpec spec);
    ~SingleProcessor() override = default;

    const SingleSpec& getSpec() const noexcept { return spec; }
    EffectModule& getModule() noexcept { return *module; }
    const ModuleInfo& getInfo() const noexcept { return module->getInfo(); }
    juce::AudioProcessorValueTreeState& getState() noexcept { return state; }
    juce::String paramId (const juce::String& suffix) const { return module->paramId (suffix); }

    // Grand bouton : la macro Amount du module (modèle Amount) ou, sinon, le paramètre « amount » ajouté par le socle
    // (0 % = sec exact, 100 % = le module tel quel, loi de Chrysalis : wet x amount^0,85). Dans ce second cas la macro
    // du module reste à 50 % (= réglages avancés tels quels).
    juce::String getAmountParamId() const { return ownAmount ? juce::String ("amount") : getInfo().macroParamId; }
    juce::String getAmountLabel() const;

    // Presets = modes du module. À appeler depuis le thread de l'interface ou de l'hôte.
    void selectMode (int index);
    int getModeIndex() const;
    int getNumModes() const noexcept { return (int) getInfo().modes.size(); }
    bool isModifiedFromMode() const;

    // Niveaux pour l'interface (crête depuis la dernière lecture), sans lock.
    float takeInputPeak() noexcept { return inputPeak.exchange (0.0f, std::memory_order_relaxed); }
    float takeOutputPeak() noexcept { return outputPeak.exchange (0.0f, std::memory_order_relaxed); }

    // juce::AudioProcessor
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return spec.name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return module->getTailSeconds(); }
    int getNumPrograms() override { return juce::jmax (1, getNumModes()); }
    int getCurrentProgram() override { return juce::jmax (0, getModeIndex()); }
    void setCurrentProgram (int index) override { selectMode (index); }
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

private:
    juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    SingleSpec spec;
    std::unique_ptr<EffectModule> module;
    juce::AudioProcessorValueTreeState state;
    std::atomic<float> inputPeak { 0.0f }, outputPeak { 0.0f };
    bool ownAmount = false;
    std::atomic<float>* amountParam = nullptr;
    juce::SmoothedValue<float> amountGain;
    juce::AudioBuffer<float> dryBuffer;
    std::vector<float> amountRamp;
    std::vector<std::vector<float>> dryDelay;   // sec retardé de la latence du module
    int dryDelayPos = 0;
    juce::AudioParameterBool* onParam = nullptr;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SingleProcessor)
};

// Lit la position de l'hôte (tempo, mesure) pour les modules calés sur le tempo.
TransportInfo readTransport (juce::AudioPlayHead* playHead);
