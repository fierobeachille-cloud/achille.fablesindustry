#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include "dsp/core/WaveformTap.h"
#include "dsp/DspUtils.h"
#include "dsp/Rack.h"
#include "state/Diagnostics.h"
#include "state/Presets.h"
#include "state/UserPresets.h"
#include "state/StateHistory.h"

namespace ParamIDs
{
    inline constexpr auto outputGain = "out_gain";
    inline constexpr auto amount = "amount";  // Dry / Wet global (0-100 %) : entrée alignée <-> sortie de la chaîne
    inline constexpr auto bypass = "bypass";  // bypass global, déclaré à l'hôte

    // Options (Q8) : désactivées par défaut, gardées dans le projet, jamais dans les presets ni le dé.
    inline constexpr auto optionMatch = "opt_match";    // Output match : sortie ramenée au niveau de l'entrée
    inline constexpr auto optionLimiter = "opt_limit";  // limiteur de sécurité en sortie (plafond 0 dBFS)
    inline constexpr auto optionMono = "opt_mono";      // écoute en mono (vérification)
    inline constexpr auto optionEco = "opt_eco";        // basse consommation (Distortion sans ADAA)

    // Paramètres retirés, lus seulement pour convertir les anciens projets (voir upgradeState).
    inline constexpr auto legacyColor = "color";  // ancienne macro Color (pente ±3 dB autour de 800 Hz), retirée en v9
}

// Version de l'état enregistré (projet, undo, A/B). 1 = jusqu'à v0.5.2 ; 2 = Dry / Wet global, sans Color ;
// 3 = HalfTime v9 (divisions, vitesses ; Tempo, Segment, Tone et macro retirés) ; 4 = HalfTime divisions + T ;
// 5 = Chorus v13 P2 (3 modes, Amount, Width, voix suivant le mode) ; 6 = Phaser v13 P3 (3 modes, Amount) ;
// 7 = Flanger v13 P4 (3 modes, Amount, Stereo en %) ; 8 = Delay v13 P5 (Clean / Vintage, état spatial, Ducking).
inline constexpr int currentStateVersion = 8;

// RealtimeSanitizer (build de test Clang, option CHRYSALIS_RTSAN) : marque le traitement audio comme
// « non bloquant » ; toute allocation ou tout lock pendant l'appel fait échouer le test. Sans effet ailleurs.
#if defined (__clang__) && defined (CHRYSALIS_RTSAN)
    #define CHRYSALIS_NONBLOCKING [[clang::nonblocking]]
#else
    #define CHRYSALIS_NONBLOCKING
#endif

class ChrysalisProcessor : public juce::AudioProcessor,
                           private juce::ValueTree::Listener,
                           private juce::Timer
{
public:
    ChrysalisProcessor();
    ~ChrysalisProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;

    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) CHRYSALIS_NONBLOCKING override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    // Pire cas : chorus avec feedback au maximum et Delay le plus long (il faut ~6 s pour tomber à -80 dB).
    double getTailLengthSeconds() const override;  // la plus longue des queues des effets allumés (10 s au moins)

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Default"; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    const Rack& getRack() const noexcept { return rack; }

    // Applique un changement de moteur en attente (Pitch Shift : Tape <-> Spectral), qui change la latence : le rack est
    // préparé de nouveau hors du thread audio, et la latence annoncée à l'hôte. Appelé par un timer ; public pour les tests.
    void applyPendingPrepare();
    WaveformTap& getWaveformTap() noexcept { return waveformTap; }  // waveforms LED (Suite 3)
    StateHistory& getHistory() noexcept { return history; }
    PresetManager& getPresets() noexcept { return presets; }

    // Presets utilisateur (v12 §7). Thread GUI.
    UserPresetLibrary& getUserPresets() noexcept { return userPresets; }
    void setUserPresetRoot (const juce::File& root) { userPresets = UserPresetLibrary (root); }  // tests
    juce::StringArray getVisibleIds() const;
    bool loadUserPreset (const UserPresetLibrary::Entry& entry);
    UserPresetLibrary::SaveResult saveUserPreset (const juce::String& name, const juce::String& category,
                                                  const juce::StringArray& tags, bool overwrite);

    // Déplace un module d'un cran dans la chaîne (-1 : plus tôt, +1 : plus tard). Thread GUI.
    void moveModule (int moduleIndex, int delta);

    // Pose l'ordre complet de la chaîne (indices des modules). Appliqué au son avec le fondu du rack. Thread GUI.
    void setChainOrder (const std::vector<int>& order);

    // Choisit un mode cranté : pose les réglages avancés du mode (comme un mini preset). Thread GUI.
    void selectMode (int moduleIndex, int modeIndex);

    // Effets affichés (par instance, pas dans les presets). Masquer un effet l'éteint, en fondu ; le réafficher
    // ne le rallume pas. Thread GUI.
    std::vector<bool> getVisibleModules() const;
    void setModuleVisible (int moduleIndex, bool shouldBeVisible);

    // Cadenas (par instance) : le dé ne touche ni aux réglages, ni à l'état allumé, ni à la place d'un effet verrouillé.
    std::vector<bool> getLockedModules() const;
    void setModuleLocked (int moduleIndex, bool shouldBeLocked);

    // Bouton dé (brief v12 §1, remplace v9 §4). Effets verrouillés jamais touchés (réglages, état, place, affichage).
    enum class DiceMode
    {
        activeOnly,  // Active FX Only : modes et réglages des effets allumés ; ordre et effets éteints intacts
        allFx        // All FX : choisit 2 à 4 effets parmi tous (masqués compris), les règle et change l'ordre
    };

    static juce::String diceModeName (DiceMode mode);
    // Anciens types (préférence d'avant v12 : 0 Active, 1 All effects, 2 Shuffle, 3 Total, 4 Gentle).
    static DiceMode diceModeFromLegacy (int legacyIndex) noexcept;

    // Type mémorisé par instance (dans l'état du projet).
    DiceMode getDiceMode() const;
    void setDiceMode (DiceMode mode);
    bool hasDiceMode() const;

    // Familles d'effets proches : au plus maxOn allumés ensemble après un tirage (v12 §1.5). Une liste pour pouvoir
    // en ajouter d'autres (un seul Reverb, un seul Delay...) sans toucher au reste.
    struct DiceFamily
    {
        juce::StringArray ids;
        int maxOn;
    };

    static const std::vector<DiceFamily>& diceFamilies();

    void randomize (DiceMode mode);
    void randomize (DiceMode mode, juce::Random& random);  // graine fixée : tirages reproductibles (tests)

    juce::AudioProcessorParameter* getBypassParameter() const override { return bypassParameter; }

    // Convertit un état enregistré par une ancienne version (Amount qui multipliait les Mix, macro Color)
    // pour qu'il sonne le plus près possible de ce qu'il était. Sans effet sur un état à jour.
    void upgradeState (juce::ValueTree& state) const;

private:
    juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

    // L'ordre de la chaîne vit dans l'état (propriété "chain") : on le transmet au rack à chaque changement,
    // y compris après chargement d'un projet, undo/redo ou A/B.
    void valueTreePropertyChanged (juce::ValueTree& tree, const juce::Identifier& property) override;
    void valueTreeRedirected (juce::ValueTree&) override { updateChainFromState(); }
    void updateChainFromState();

    // Le rack doit être construit avant l'APVTS : ses modules déclarent leurs paramètres.
    Rack rack;

public:
    juce::AudioProcessorValueTreeState apvts;

    // Crête de sortie : écrite par l'audio, lue et remise à zéro par l'interface.
    std::atomic<float> outputPeak { 0.0f };
    WaveformTap waveformTap;

    // Journal de diagnostic (inactif sauf variable d'environnement CHRYSALIS_DIAG).
    Diagnostics diagnostics;

private:
    void prepareAudio (double sampleRate, int samplesPerBlock);  // sous prepareLock
    void timerCallback() override { applyPendingPrepare(); }

    juce::SpinLock prepareLock;  // jamais attendu par le thread audio (try-lock : un bloc en silence pendant la préparation)
    double preparedRate = 0.0;
    int preparedBlockSize = 0;

    StateHistory history { apvts };
    PresetManager presets { apvts };
    UserPresetLibrary userPresets;

    void applyDryWet (juce::AudioBuffer<float>& buffer, int numChannels, int numSamples) noexcept;
    static bool isFinite (const juce::AudioBuffer<float>& buffer) noexcept
    {
        for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
            if (! DspUtils::allFinite (buffer.getReadPointer (ch), buffer.getNumSamples()))
                return false;

        return true;
    }
    void setParameter (const juce::String& id, float value);

    std::atomic<float>* outputGainDb = nullptr;
    std::atomic<float>* amountParam = nullptr;
    std::atomic<float>* bypassParam = nullptr;
    juce::AudioProcessorParameter* bypassParameter = nullptr;
    juce::SmoothedValue<float> outputGain;

    // Options (Q8).
    std::atomic<float>* matchParam = nullptr;
    std::atomic<float>* limiterParam = nullptr;
    std::atomic<float>* monoParam = nullptr;
    std::atomic<float>* ecoParam = nullptr;
    float inputPower = 0.0f, outputPower = 0.0f, powerCoeff = 0.0001f;  // Output match : niveaux moyens (1,5 s)
    juce::SmoothedValue<float> matchGain { 1.0f };
    void applyOptions (juce::AudioBuffer<float>& chunk, int numChannels, int numSamples) noexcept;
    juce::SmoothedValue<float> dryWet { 1.0f };

    // Bypass global : fondu entre le signal traité et l'entrée, retardée de la latence du rack.
    juce::SmoothedValue<float> processedAmount { 1.0f };
    juce::AudioBuffer<float> dryBuffer;
    FixedDelay dryDelay;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ChrysalisProcessor)
};
