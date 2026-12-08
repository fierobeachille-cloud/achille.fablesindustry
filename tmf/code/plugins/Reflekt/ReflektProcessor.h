#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

// Reflekt : réverbération d'époque, réglages simples et proportionnels.
// Quatre espaces : Plate (structure de plaque de Dattorro, 1997), Hall, Room et Cloud (réseau de 8 lignes à retour,
// matrice de Householder, modulation aléatoire lissée par ligne, déclin en 3 bandes). Trois époques : 1978 (bande
// passante étroite, grain des premières machines numériques), 1986 (plus large, chorus marqué), Now (pleine bande,
// modulation aléatoire discrète). Amount dose tout : 0 % = sortie sèche exacte ; en montant, la réverbe monte
// (wet x a^0,85), s'agrandit et dure plus. Le sec n'est jamais touché. Aucune latence.
namespace rfk
{
    enum class Space { plate = 0, hall, room, cloud };
    enum class Era { y1978 = 0, y1986, now };

    struct Preset
    {
        juce::String name;
        Space space;
        Era era;
        float decay, predelay, size, tone, bass, damping, width, modulation;
    };

    const std::vector<Preset>& factoryPresets();

    // Ligne à retard circulaire (taille puissance de 2), lecture entière ou interpolée.
    struct Line
    {
        std::vector<float> buf;
        int mask = 0, pos = 0;
        void prepare (int minSize)
        {
            int s = 1;
            while (s < minSize) s <<= 1;
            buf.assign ((size_t) s, 0.0f);
            mask = s - 1;
            pos = 0;
        }
        void clear() { std::fill (buf.begin(), buf.end(), 0.0f); }
        void push (float x) noexcept { pos = (pos + 1) & mask; buf[(size_t) pos] = x; }
        float at (int d) const noexcept { return buf[(size_t) ((pos - d) & mask)]; }
        float atFrac (float d) const noexcept
        {
            const int i = (int) d;
            const float t = d - (float) i;
            const float a = at (i), b = at (i + 1);
            return a + (b - a) * t;
        }
    };

    // Passe-tout de Schroeder sur une ligne (lecture éventuellement modulée).
    struct AllpassLine
    {
        Line line;
        float process (float x, float delay, float g) noexcept
        {
            const float d = line.atFrac (delay);
            const float v = x + g * d;
            line.push (v);
            return d - g * v;
        }
    };
}

class ReflektProcessor : public juce::AudioProcessor
{
public:
    ReflektProcessor();
    ~ReflektProcessor() override = default;

    juce::AudioProcessorValueTreeState& getState() noexcept { return state; }

    int getPresetIndex() const noexcept { return presetIndex.load(); }
    void loadPreset (int index);
    bool isModifiedFromPreset() const;
    static int getNumPresets() { return (int) rfk::factoryPresets().size(); }

    // Pour le dessin : temps de déclin effectifs (s) grave / médium / aigu, pré-délai (s), niveau de réverbe.
    struct Shape { float lowT60, midT60, highT60, predelay, wet; };
    Shape getShape() const;
    float takeWetPeak() noexcept { return wetPeak.exchange (0.0f, std::memory_order_relaxed); }

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Reflekt"; }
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

private:
    static constexpr int fdnSize = 8;

    struct Band3
    {
        float lowZ = 0.0f, highZ = 0.0f;
        // Sépare en grave (< ~250 Hz), aigu (> ~4 kHz) et médium, applique un gain par bande.
        float process (float x, float aLow, float aHigh, float gLow, float gMid, float gHigh) noexcept
        {
            lowZ += aLow * (x - lowZ);
            highZ += aHigh * (x - highZ);
            const float low = lowZ, high = x - highZ, mid = x - low - high;
            return gLow * low + gMid * mid + gHigh * high;
        }
    };

    void processFdn (float inL, float inR, float& outL, float& outR, float sizeScale, float modDepth, bool freeze) noexcept;
    void processPlate (float in, float& outL, float& outR, float modDepth, bool freeze) noexcept;
    void updateDecay (float t60, float bass, float damping, float sizeScale, bool freeze);

    juce::AudioProcessorValueTreeState state;
    std::atomic<float>* amountP = nullptr, * spaceP = nullptr, * eraP = nullptr, * decayP = nullptr, * predelayP = nullptr,
                      * sizeP = nullptr, * toneP = nullptr, * bassP = nullptr, * dampingP = nullptr, * widthP = nullptr,
                      * modP = nullptr, * freezeP = nullptr;

    double sr = 44100.0;
    rfk::Line predelay;
    std::array<rfk::AllpassLine, 4> inputDiffusers;

    // Réseau à 8 lignes.
    std::array<rfk::Line, fdnSize> lines;
    std::array<float, fdnSize> baseLen {}, gLow {}, gMid {}, gHigh {};
    std::array<Band3, fdnSize> bands;
    std::array<float, fdnSize> modValue {}, modTarget {};
    std::array<int, fdnSize> modCounter {};
    float aLow = 0.0f, aHigh = 0.0f;

    // Plaque (Dattorro).
    rfk::Line plateD1, plateD2, plateD3, plateD4;
    rfk::AllpassLine plateAp1, plateAp2, plateAp3, plateAp4;
    std::array<rfk::AllpassLine, 4> plateIn;
    float plateBw = 0.0f, plateDamp1 = 0.0f, plateDamp2 = 0.0f, plateFb = 0.0f, plateDecay = 0.5f, plateDampCoef = 0.0f, plateLowZ1 = 0.0f, plateLowZ2 = 0.0f;
    double platePhase = 0.0;
    double plateScale = 1.0;

    // Époque : bande passante de sortie, grain.
    std::array<float, 2> eraLp1 {}, eraLp2 {}, toneZ {};
    float eraCoef = 1.0f, toneCoef = 0.0f;
    float quantStep = 0.0f;

    juce::Random random;
    juce::SmoothedValue<float> wetGain, sizeSmoothed;
    std::atomic<float> wetPeak { 0.0f };
    std::atomic<int> presetIndex { 0 };
    float lastT60 = -1.0f, lastBass = -1.0f, lastDamp = -1.0f, lastSize = -1.0f;
    bool lastFreeze = false;
    int lastSpace = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ReflektProcessor)
};
