#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include "engine/Params.h"
#include "engine/Presets.h"
#include "engine/Rack.h"

// PARALLEL : rack d'effets vocaux parallèles, à placer sur une piste auxiliaire. Sortie 100 % wet (aucune voix sèche).
class ParallelProcessor : public juce::AudioProcessor, private juce::AudioProcessorParameter::Listener
{
public:
    ParallelProcessor();
    ~ParallelProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    // BYPASS : le paramètre « bypass » est celui de l'hôte (VST3) ; un hôte qui contourne quand même le plugin passe par
    // processBlockBypassed, traité de la même façon : jamais la voix sèche, les traînes finissent.
    juce::AudioProcessorParameter* getBypassParameter() const override { return apvts.getParameter (Params::bypassId); }
    void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return Rack::tailSeconds; }

    int getNumPrograms() override;
    int getCurrentProgram() override;
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState& getState() noexcept { return apvts; }
    juce::UndoManager& getUndoManager() noexcept { return undoManager; }
    Rack& getRack() noexcept { return rack; }

    // Presets d'usine : index courant (-1 si aucun) et « modifié » (un réglage a bougé depuis le chargement).
    void loadPreset (int index);

    // Presets utilisateur (0.2.0) : un fichier XML par preset dans Documents\FABLES AUDIO\Parallel\Presets. Tous les
    // réglages sauf THROW et BYPASS. Un preset chargé est retenu par son nom (sauvé avec le projet).
    static juce::File userPresetFolder();
    static juce::Array<juce::File> getUserPresets();
    bool saveUserPreset (const juce::String& name);
    bool loadUserPreset (const juce::File& file);
    juce::String getUserPresetName() const { return userPresetName; }

    // A/B (0.4.0) : deux jeux de réglages pour comparer. La première bascule copie A dans B ; ensuite chaque bascule garde
    // l'état courant dans son emplacement et rappelle l'autre (avec son nom de preset). THROW et BYPASS ne changent pas.
    void switchAB();
    int getABSlot() const noexcept { return abSlot; }
    int getPresetIndex() const noexcept { return presetIndex; }
    juce::String getPresetName() const;
    bool isPresetModified() const noexcept { return presetModified.load(); }

    // SOLO (Alt + clic ou clic droit sur ON) : état de séance, ni sauvé ni automatisable ; l'éditeur le lève en se fermant.
    void setSolo (int module) noexcept { solo.store (module); }
    int getSolo() const noexcept { return solo.load(); }

    // Alt + clic sur BYPASS : coupe aussi les traînes (lu une fois par le thread audio).
    void requestTailCut() noexcept { cutRequest.store (true); }

private:
    RackSettings readSettings() noexcept;

    // Un réglage qui bouge hors chargement de preset : le preset passe en « modifié » (étoile). N'importe quel thread.
    void parameterValueChanged (int index, float) override
    {
        if (! applyingPreset.load() && index != throwIndex && index != bypassIndex)  // gestes de jeu, pas des réglages
            presetModified = true;
    }
    void parameterGestureChanged (int, bool) override {}

    juce::UndoManager undoManager;
    juce::AudioProcessorValueTreeState apvts;
    Rack rack;

    struct ModuleParams
    {
        std::atomic<float>* mode = nullptr;
        std::atomic<float>* knob = nullptr;
        std::atomic<float>* level = nullptr;
        std::atomic<float>* on = nullptr;
    };

    std::array<ModuleParams, Params::numModules> moduleParams;
    std::atomic<float>* delayDivision = nullptr;
    std::atomic<float>* duck = nullptr;
    std::atomic<float>* width = nullptr;
    std::atomic<float>* comp = nullptr;
    std::atomic<float>* output = nullptr;
    std::atomic<float>* delayToReverb = nullptr;
    std::atomic<float>* duckSpeed = nullptr;
    std::atomic<float>* throwParam = nullptr;
    std::atomic<float>* bypassParam = nullptr;
    std::atomic<bool> cutRequest { false }, hostBypassed { false };
    std::atomic<int> solo { -1 };

    double lastBpm = 120.0;
    int presetIndex = 0, throwIndex = -1, bypassIndex = -1, abSlot = 0;
    std::array<juce::ValueTree, 2> abStates;
    juce::String userPresetName;
    std::atomic<bool> presetModified { false }, applyingPreset { false };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ParallelProcessor)
};
