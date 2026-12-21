#pragma once

#include "../EffectModule.h"
#include "../core/Svf.h"

#include <array>

// Catalogue v9 §16, module 11 (Color) : bitcrusher. Deux dégradations numériques réglées séparément :
//   Bits : quantification de 16 à 1 bit (continue : 6,5 bits existe), pas q = 2 / 2^bits, arrondi au plus proche
//          (le zéro reste zéro : silence = silence) ;
//   Rate : fréquence d'échantillonnage réduite de 48 kHz à 500 Hz par maintien (sample & hold), avec un Jitter qui rend
//          la cadence irrégulière (texture moins « propre »).
// Drive pousse le signal dans la quantification (plus de marches) puis le niveau est rendu. Tone adoucit le haut
// (passe-bas 12 dB/oct) : les raies d'aliasing sont voulues, Tone dose leur dureté.
class Bitcrusher : public EffectModule
{
public:
    Bitcrusher();

    // Quantification d'un échantillon à « bits » bits (1 à 16, continu), utilisée aussi par les tests.
    static float quantize (float x, float bits) noexcept;

protected:
    void addModuleParameters (juce::AudioProcessorParameterGroup& group) override;
    void attachModule (juce::AudioProcessorValueTreeState& apvts) override;
    void prepareModule (const juce::dsp::ProcessSpec& spec) override;
    void processWet (juce::dsp::AudioBlock<float> block) noexcept override;
    void resetModule() noexcept override;

private:
    float bitsTarget() const noexcept;  // macro comprise
    float rateTarget() const noexcept;  // Hz, macro comprise

    std::atomic<float>* bitsParam = nullptr;
    std::atomic<float>* rateParam = nullptr;
    std::atomic<float>* jitterParam = nullptr;
    std::atomic<float>* driveParam = nullptr;
    std::atomic<float>* toneParam = nullptr;

    double sampleRate = 44100.0;
    juce::SmoothedValue<float> bits, jitter, drive;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> rateHz { 48000.0f }, toneHz { 12000.0f };
    Svf::Coeffs toneCoeffs;
    std::array<Svf, 2> tone;
    std::array<float, 2> held {};
    double holdCounter = 1.0, nextHold = 1.0;
    juce::Random random { 0xb17 };

    static constexpr int controlInterval = 32;
};
