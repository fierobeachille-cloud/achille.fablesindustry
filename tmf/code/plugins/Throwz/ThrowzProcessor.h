#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include "Ekoz/EkozProcessor.h"
#include "Reflekt/ReflektProcessor.h"

// Throwz : effets de « throw » pour la voix. Tant que THROW est tenu (bouton ou automation), la voix part dans l'effet ;
// au relâché, seule la traîne continue. Six modes reprennent les moteurs de la suite : Plate, Hall, Cloud (Reflekt),
// Echo, Ping (Ekoz), Echo+Verb (Ekoz dans Reflekt). REVERSE retourne la traîne par fenêtres calées sur le tempo (la
// montée arrive sur le temps suivant), HOLD fige la traîne, KILL la coupe net. Le retour est filtré (Low / High cut),
// élargi, baissé par la voix elle-même (Duck) ; DRY CUT baisse la voix sèche pendant le throw.
// Hors throw et traîne éteinte : sortie sèche exacte. Aucune latence.
namespace thz
{
    enum class Mode { plate = 0, hall, cloud, echo, ping, echoVerb };

    struct Preset
    {
        juce::String name;
        Mode mode;
        int division;
        float length, lowCut, highCut, duck, width, swell, level, dryCut;
        bool reverse, always;
    };

    const std::vector<Preset>& factoryPresets();

    // Tête de lecture fixe donnée aux moteurs hébergés : le tempo de l'hôte.
    struct FixedHead : juce::AudioPlayHead
    {
        double bpm = 120.0;
        juce::Optional<PositionInfo> getPosition() const override
        {
            PositionInfo info;
            info.setBpm (bpm);
            return info;
        }
    };

    // Filtre à variable d'état (Cytomic, 12 dB/oct), passe-haut et passe-bas.
    struct Svf
    {
        float ic1 = 0.0f, ic2 = 0.0f;
        void reset() noexcept { ic1 = ic2 = 0.0f; }
        // mode 0 = passe-bas, 1 = passe-haut.
        float process (float x, float g, float k, int mode) noexcept
        {
            const float a1 = 1.0f / (1.0f + g * (g + k)), a2 = g * a1, a3 = g * a2;
            const float v3 = x - ic2;
            const float v1 = a1 * ic1 + a2 * v3;
            const float v2 = ic2 + a2 * ic1 + a3 * v3;
            ic1 = 2.0f * v1 - ic1;
            ic2 = 2.0f * v2 - ic2;
            return mode == 0 ? v2 : x - k * v1 - v2;
        }
    };
}

class ThrowzProcessor : public juce::AudioProcessor
{
public:
    ThrowzProcessor();
    ~ThrowzProcessor() override = default;

    juce::AudioProcessorValueTreeState& getState() noexcept { return state; }

    int getPresetIndex() const noexcept { return presetIndex.load(); }
    void loadPreset (int index);
    bool isModifiedFromPreset() const;
    static int getNumPresets() { return (int) thz::factoryPresets().size(); }

    // Pour le dessin : niveau du retour (crête depuis la dernière lecture), envoi en cours (0..1), voix.
    float takeWetPeak() noexcept { return wetPeak.exchange (0.0f, std::memory_order_relaxed); }
    float takeInPeak() noexcept { return inPeak.exchange (0.0f, std::memory_order_relaxed); }
    float getSendLevel() const noexcept { return sendLevel.load (std::memory_order_relaxed); }
    double getBpm() const noexcept { return bpm.load(); }

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Throwz"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 25.0; }
    int getNumPrograms() override { return getNumPresets(); }
    int getCurrentProgram() override { return juce::jmax (0, presetIndex.load()); }
    void setCurrentProgram (int index) override { loadPreset (index); }
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    static constexpr double maxReverseSeconds = 4.0;

private:
    void configureEngines (thz::Mode mode, float length, bool hold, bool killed, bool clearVerb) noexcept;
    void processChunk (float* L, float* R, int n) noexcept;
    float reverseSample (int ch) noexcept;

    juce::AudioProcessorValueTreeState state;
    std::atomic<float>* throwP = nullptr, * latchP = nullptr, * alwaysP = nullptr, * modeP = nullptr, * reverseP = nullptr,
                      * holdP = nullptr, * killP = nullptr, * divisionP = nullptr, * lengthP = nullptr, * lowCutP = nullptr,
                      * highCutP = nullptr, * duckP = nullptr, * widthP = nullptr, * swellP = nullptr, * levelP = nullptr,
                      * dryCutP = nullptr;

    EkozProcessor echo;
    ReflektProcessor verb;
    thz::FixedHead echoHead, verbHead;
    juce::MidiBuffer noMidi;

    double sr = 44100.0;
    int maxBlock = 512;
    std::atomic<double> bpm { 120.0 };
    juce::AudioBuffer<float> sendBuf, echoBuf, verbBuf;
    juce::AudioBuffer<float> ctrlBuf;   // par échantillon : [0] gain du sec (DRY CUT), [1] gain du retour (duck x kill)

    // Enveloppes : envoi (THROW ou ALWAYS), throw seul (pour DRY CUT), ducking, coupure (KILL), porte de silence.
    float sendEnv = 0.0f, throwEnv = 0.0f, duckEnv = 0.0f, killGain = 1.0f, gateGain = 0.0f, reverseMix = 0.0f;
    bool wasKilled = false, killLatched = false;
    int idleSamples = 0;

    // Reverse : mémoire du retour et lectures à rebours (fenêtres de Hann, recouvrement 50 %).
    struct Grain { int start = 0, length = 1, pos = 0; bool active = false; };
    std::array<std::vector<float>, 2> revRing;
    int revMask = 0, revPos = 0, hopCounter = 0;
    std::array<Grain, 3> grains;

    std::array<std::array<thz::Svf, 2>, 2> filters;   // [canal][passe-haut, passe-bas]
    juce::SmoothedValue<float> levelGain, lowCutHz, highCutHz;

    std::atomic<float> wetPeak { 0.0f }, inPeak { 0.0f }, sendLevel { 0.0f };
    std::atomic<int> presetIndex { 0 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ThrowzProcessor)
};
