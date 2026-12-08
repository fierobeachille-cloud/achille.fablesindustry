#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>

#include "FilterDesign.h"

// Fragmentz : égaliseur 8 bandes à courbe dessinée (façon égaliseur de mastering moderne).
// Chaque bande : type, fréquence, gain, Q, pente, placement stéréo (stéréo, gauche, droite, mid, side), et une part
// dynamique (la bande bouge de « Dyn » dB quand le signal dans sa zone passe le seuil). Amount dose toute la courbe
// (0 % = à plat, 100 % = la courbe dessinée, 200 % = le double). Drive + Character : couleur de saturation
// « d'époque » après l'égaliseur. Aucune latence.
namespace frz
{
    constexpr int numBands = 8;

    inline juce::String bandId (int band, const char* suffix) { return "b" + juce::String (band + 1) + "_" + suffix; }

    // Fifo sans verrou pour l'analyseur (échantillons mono, audio vers interface).
    class AnalyzerFifo
    {
    public:
        void push (const float* data, int n) noexcept
        {
            const auto scope = fifo.write (n);
            if (scope.blockSize1 > 0) std::copy (data, data + scope.blockSize1, buffer.begin() + scope.startIndex1);
            if (scope.blockSize2 > 0) std::copy (data + scope.blockSize1, data + scope.blockSize1 + scope.blockSize2, buffer.begin() + scope.startIndex2);
        }

        int pull (float* dest, int maxN) noexcept
        {
            const auto scope = fifo.read (juce::jmin (maxN, fifo.getNumReady()));
            if (scope.blockSize1 > 0) std::copy (buffer.begin() + scope.startIndex1, buffer.begin() + scope.startIndex1 + scope.blockSize1, dest);
            if (scope.blockSize2 > 0) std::copy (buffer.begin() + scope.startIndex2, buffer.begin() + scope.startIndex2 + scope.blockSize2, dest + scope.blockSize1);
            return scope.blockSize1 + scope.blockSize2;
        }

        void clear() noexcept { fifo.reset(); }

    private:
        static constexpr int size = 32768;
        juce::AbstractFifo fifo { size };
        std::vector<float> buffer = std::vector<float> ((size_t) size);
    };

    struct Preset
    {
        struct Band
        {
            BandType type = BandType::bell;
            float freq = 1000.0f, gain = 0.0f, q = 0.71f;
            int slope = 1, stereo = 0;
            float dyn = 0.0f, thr = -24.0f;
        };
        juce::String name;
        std::vector<std::pair<int, Band>> bands;   // (index de bande, réglages) ; les autres bandes sont éteintes
        float drive = 0.0f;                         // %
        int character = 0;
        float output = 0.0f;
    };

    const std::vector<Preset>& factoryPresets();
}

class FragmentzProcessor : public juce::AudioProcessor
{
public:
    FragmentzProcessor();
    ~FragmentzProcessor() override = default;

    juce::AudioProcessorValueTreeState& getState() noexcept { return state; }

    // Lecture des réglages d'une bande (thread interface) : type, fréquence, gain dosé par Amount, etc.
    frz::BandSettings getBandSettings (int band, bool applyAmount = true) const;
    bool isBandOn (int band) const;
    int getBandStereo (int band) const;
    float getBandDynamicGainDb (int band) const noexcept { return bandDynDb[(size_t) band].load (std::memory_order_relaxed); }
    float getAmount() const;
    double getCurrentSampleRate() const noexcept { return sampleRateUsed.load(); }

    // Presets d'usine.
    int getPresetIndex() const noexcept { return presetIndex.load(); }
    void loadPreset (int index);
    bool isModifiedFromPreset() const;
    static int getNumPresets() { return (int) frz::factoryPresets().size(); }

    // Analyseur (avant / après).
    frz::AnalyzerFifo preFifo, postFifo;
    std::atomic<bool> analyzerWanted { false };

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Fragmentz"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return getNumPresets(); }
    int getCurrentProgram() override { return juce::jmax (0, presetIndex.load()); }
    void setCurrentProgram (int index) override { loadPreset (index); }
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

private:
    struct BandParams
    {
        std::atomic<float>* on = nullptr, * type = nullptr, * freq = nullptr, * gain = nullptr, * q = nullptr,
                          * slope = nullptr, * stereo = nullptr, * dyn = nullptr, * thr = nullptr;
    };

    struct BandState
    {
        // Valeurs lissées (fréquence et Q en log, gain en dB).
        double logF = std::log (1000.0), gainDb = 0.0, logQ = std::log (0.707);
        double mix = 0.0, mixTarget = 0.0; // fondu marche / arrêt
        bool initialised = false;
        frz::BandType type = frz::BandType::bell;
        int slope = 1, stereo = 0, numSections = 1;
        std::array<frz::Biquad, frz::maxSections> coeffs {};
        double lastLogF = 0, lastGain = 1.0e9, lastLogQ = 0;
        // États des filtres (forme directe II transposée), 2 canaux.
        std::array<std::array<std::array<double, 2>, frz::maxSections>, 2> z {};
        // Détection de la part dynamique.
        frz::Biquad side {};
        bool sideActive = false;
        std::array<double, 2> sideZ {};
        double env = 0.0, dynDb = 0.0;
    };

    void updateBand (int b, BandState& s, double amount);
    void processBand (BandState& s, float* L, float* R, int numChannels, int n);

    juce::AudioProcessorValueTreeState state;
    std::array<BandParams, frz::numBands> bandParams;
    std::array<BandState, frz::numBands> bands;
    std::array<std::atomic<float>, frz::numBands> bandDynDb {};
    std::atomic<float>* amountParam = nullptr, * driveParam = nullptr, * characterParam = nullptr, * outputParam = nullptr;

    std::atomic<double> sampleRateUsed { 44100.0 };
    double sr = 44100.0;
    double smoothCoef = 0.0, mixStep = 0.0, envAttack = 0.0, envRelease = 0.0, dynSmooth = 0.0;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> outGain;
    juce::SmoothedValue<float> driveSmoothed;
    std::array<double, 2> adaaPrev {}, dcX {}, dcY {}, tapeLp {};
    double dcCoef = 0.0;
    std::vector<float> monoTmp;

    std::atomic<int> presetIndex { 0 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (FragmentzProcessor)
};
