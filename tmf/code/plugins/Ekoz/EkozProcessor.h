#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

// Ekoz : delay d'époque, réglages simples et proportionnels.
// Quatre moteurs : Tape (trois têtes de lecture à T, 2T, 3T, façon écho à bande des années 70), BBD (puce analogique :
// répétitions sombres qui s'assombrissent avec le temps, légère modulation), Digital (net) et Diffuse (répétitions
// étalées en nuage). Age dose l'usure : wow / flutter, perte d'aigu et de grave, saturation dans la boucle, souffle.
// Amount dose tout : 0 % = sortie sèche exacte ; en montant, les échos montent (wet x a^0,85) et durent plus
// (Repeats x (0,4 + 0,6 a)). Le sec n'est jamais touché. Aucune latence.
namespace ekz
{
    enum class Engine { tape = 0, bbd, digital, diffuse };

    // Divisions au tempo (en noires).
    struct Division { const char* name; double beats; };
    inline const std::array<Division, 11>& divisions()
    {
        static const std::array<Division, 11> d { { { "1/16", 0.25 }, { "1/8T", 1.0 / 3.0 }, { "1/16D", 0.375 }, { "1/8", 0.5 },
                                                    { "1/4T", 2.0 / 3.0 }, { "1/8D", 0.75 }, { "1/4", 1.0 }, { "1/2T", 4.0 / 3.0 },
                                                    { "1/4D", 1.5 }, { "1/2", 2.0 }, { "1/1", 4.0 } } };
        return d;
    }

    // Têtes actives (Tape) : masques sur T, 2T, 3T.
    struct Heads { const char* name; int mask; };
    inline const std::array<Heads, 7>& headSets()
    {
        static const std::array<Heads, 7> h { { { "1", 1 }, { "2", 2 }, { "3", 4 }, { "1+2", 3 }, { "2+3", 6 }, { "1+3", 5 }, { "1+2+3", 7 } } };
        return h;
    }

    struct Preset
    {
        juce::String name;
        Engine engine;
        bool sync;
        int division;
        float timeMs, repeats, age;
        int heads, stereo;
        float tone, duck;
    };

    const std::vector<Preset>& factoryPresets();

    // Train d'échos prévu (pour le dessin) : instants (s) et niveaux (linéaires).
    struct Echo { double time; float level; };
}

class EkozProcessor : public juce::AudioProcessor
{
public:
    EkozProcessor();
    ~EkozProcessor() override = default;

    juce::AudioProcessorValueTreeState& getState() noexcept { return state; }

    int getPresetIndex() const noexcept { return presetIndex.load(); }
    void loadPreset (int index);
    bool isModifiedFromPreset() const;
    static int getNumPresets() { return (int) ekz::factoryPresets().size(); }

    double getDelaySeconds() const noexcept;      // temps T actuel (tempo de l'hôte ou ms)
    std::vector<ekz::Echo> predictEchoes (double windowSeconds) const;
    float takeWetPeak() noexcept { return wetPeak.exchange (0.0f, std::memory_order_relaxed); }
    double getBpm() const noexcept { return bpm.load(); }

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Ekoz"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 12.0; }
    int getNumPrograms() override { return getNumPresets(); }
    int getCurrentProgram() override { return juce::jmax (0, presetIndex.load()); }
    void setCurrentProgram (int index) override { loadPreset (index); }
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    static constexpr double maxTimeSeconds = 2.0;   // T maximum (3T = 6 s)

private:
    struct OnePole
    {
        float z = 0.0f;
        float lp (float x, float a) noexcept { z += a * (x - z); return z; }
    };

    struct Allpass
    {
        std::vector<float> buf;
        int pos = 0;
        float process (float x, float g) noexcept
        {
            const float d = buf[(size_t) pos];
            const float y = -g * x + d;
            buf[(size_t) pos] = x + g * y;
            pos = (pos + 1) % (int) buf.size();
            return y;
        }
    };

    float readLine (int ch, double delaySamples) const noexcept;

    juce::AudioProcessorValueTreeState state;
    std::atomic<float>* amountP = nullptr, * syncP = nullptr, * divisionP = nullptr, * timeP = nullptr, * repeatsP = nullptr,
                      * ageP = nullptr, * engineP = nullptr, * headsP = nullptr, * stereoP = nullptr, * toneP = nullptr,
                      * duckP = nullptr, * outputP = nullptr;

    double sr = 44100.0;
    std::atomic<double> bpm { 120.0 };
    std::array<std::vector<float>, 2> line;
    int lineMask = 0, writePos = 0;
    double delaySmoothed = 0.0;
    std::array<float, 2> fbState {};
    std::array<OnePole, 2> lpA, lpB, hpState;
    std::array<std::array<Allpass, 4>, 2> diffusers;
    double wowPhase = 0.0, flutterPhase = 0.0;
    float drift = 0.0f, driftTarget = 0.0f;
    int driftCounter = 0;
    juce::Random random;
    float duckEnv = 0.0f;
    juce::SmoothedValue<float> wetGain, feedbackGain, ageSmoothed, outGain;
    std::atomic<float> wetPeak { 0.0f };
    std::atomic<int> presetIndex { 0 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (EkozProcessor)
};
