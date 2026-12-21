#pragma once

#include "../EffectModule.h"
#include "../core/Svf.h"

#include <array>
#include <vector>

// Catalogue v9 §16, module 5 (Modulation) : doublage. 2 ou 4 « prises » de la même source, chacune un peu en retard
// (Time, 5 à 40 ms, écarté entre les voix) et un peu désaccordée (Detune : retard qui dérive lentement, quelques
// cents), réparties dans l'image stéréo (Width). Le wet ne contient que les doublures ; le Mix (puissance constante)
// les ajoute au son d'origine. Contrairement au Hyper Chorus : retards plus longs, dérive lente et irrégulière
// (pas de LFO audible), aucune réinjection.
class Doubler : public EffectModule
{
public:
    Doubler();

    static constexpr int maxVoices = 4;
    static constexpr double maxTimeMs = 40.0, maxDriftMs = 4.0;

protected:
    void addModuleParameters (juce::AudioProcessorParameterGroup& group) override;
    void attachModule (juce::AudioProcessorValueTreeState& apvts) override;
    void prepareModule (const juce::dsp::ProcessSpec& spec) override;
    void processWet (juce::dsp::AudioBlock<float> block) noexcept override;
    void resetModule() noexcept override;
    float getDefaultMix() const noexcept override { return 45.0f; }
    MixLaw getMixLaw() const noexcept override { return MixLaw::equalPower; }

private:
    float detuneTarget() const noexcept;  // cents, macro comprise
    float widthTarget() const noexcept;   // 0..1, macro comprise
    float readLine (float delaySamples) const noexcept;

    std::atomic<float>* timeParam = nullptr;
    std::atomic<float>* detuneParam = nullptr;
    std::atomic<float>* widthParam = nullptr;
    std::atomic<float>* voicesParam = nullptr;
    std::atomic<float>* toneParam = nullptr;

    double sampleRate = 44100.0;
    juce::SmoothedValue<float> timeMs, detune, width, voiceCount;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> toneHz { 12000.0f };
    Svf::Coeffs toneCoeffs;
    std::array<Svf, 2> tone;
    std::array<float, maxVoices> driftPhase {}, driftSamples {}, panLeft {}, panRight {};

    std::vector<float> line;  // mono : la somme L + R, pour que chaque voix reparte du même son
    int lineSize = 1, lineMask = 0, writePos = 0;

    static constexpr int controlInterval = 32;
};
