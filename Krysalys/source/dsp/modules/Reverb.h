#pragma once

#include "../EffectModule.h"
#include "../core/EraReverb.h"
#include "../core/ReverbNetwork.h"
#include "../core/Svf.h"

#include <array>

// Catalogue v9 §16, module 8 (Space) : reverb à réseau de 8 lignes rebouclées (voir core/ReverbNetwork.h).
// Modes en mots (Hall, Room, Plate, Ambient, Shimmer, Vintage), macro Size (plus grande et plus longue), Freeze.
// v0.11 : second moteur repris de Reflekt (core/EraReverb.h), choisi par Engine (Plate, Hall, Cloud ; Modern = le réseau
// d'origine) et par les modes Plate 78, Hall 86 et Cloud ; Era, Low decay et High decay ne concernent que lui, Shimmer et
// Early que le réseau d'origine. Changer de moteur : fondu de 25 ms, puis le nouveau repart à vide.
// Jamais d'auto-oscillation : le gain de boucle reste sous 1, Shimmer compris ; Freeze tient la queue à gain 1 exact.
class Reverb : public EffectModule
{
public:
    Reverb();

    // Durée de queue à déclarer à l'hôte pour les réglages actuels (RT60 x 1,4 + pré-délai), en secondes.
    double getTailSeconds() const noexcept override;

protected:
    void addModuleParameters (juce::AudioProcessorParameterGroup& group) override;
    void attachModule (juce::AudioProcessorValueTreeState& apvts) override;
    void prepareModule (const juce::dsp::ProcessSpec& spec) override;
    void processWet (juce::dsp::AudioBlock<float> block) noexcept override;
    void resetModule() noexcept override;
    float getDefaultMix() const noexcept override { return 25.0f; }
    MixLaw getMixLaw() const noexcept override { return MixLaw::equalPower; }

private:
    void processNetwork (float* left, float* right, int numSamples) noexcept;
    void processEra (float* left, float* right, int numSamples) noexcept;
    int engineTarget() const noexcept;

    // Macro Size (brief v12 §4.5) : course non linéaire, fine jusqu'au milieu puis extrême.
    float sizeAmount() const noexcept;   // -1..1 (0 = macro au milieu)
    float sizeGrowth() const noexcept;   // 0..1, seulement au-dessus du milieu, au carré
    float roomTarget() const noexcept;   // secondes, macro comprise
    float decayTarget() const noexcept;  // secondes, macro comprise
    float decayMultiplier() const noexcept;
    float decayLimit() const noexcept;   // secondes, plus court avec Shimmer
    ReverbNetwork::Control currentControl() noexcept;

    std::atomic<float>* roomParam = nullptr;
    std::atomic<float>* decayParam = nullptr;
    std::atomic<float>* preDelayParam = nullptr;
    std::atomic<float>* diffusionParam = nullptr;
    std::atomic<float>* earlyParam = nullptr;
    std::atomic<float>* freezeParam = nullptr;
    std::atomic<float>* lowCutParam = nullptr;
    std::atomic<float>* highCutParam = nullptr;
    std::atomic<float>* modulationParam = nullptr;
    std::atomic<float>* shimmerParam = nullptr;
    std::atomic<float>* widthParam = nullptr;
    std::atomic<float>* engineParam = nullptr;
    std::atomic<float>* eraParam = nullptr;
    std::atomic<float>* lowDecayParam = nullptr;
    std::atomic<float>* highDecayParam = nullptr;

    double sampleRate = 44100.0;
    ReverbNetwork network;

    // Room glisse à vitesse limitée (les longueurs des lignes changent : la hauteur bouge un instant, sans clic).
    float roomNow = 0.04f, roomGoal = 0.04f;
    static constexpr float maxRoomSpeed = 0.05f;  // secondes de Room par seconde
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> decaySeconds { 2.5f },
        dampingHz { 8000.0f }, lowCutHz { 80.0f };
    juce::SmoothedValue<float> diffusion, early, freeze, modulation, shimmer, width, sizeGain;
    Svf::Coeffs lowCutCoeffs;
    std::array<Svf, 2> lowCut;

    EraReverb era;
    int engine = 0;            // 0 : réseau d'origine ; sinon 1 Plate, 2 Hall, 3 Cloud, plus 4 x l'époque
    float engineGain = 1.0f;   // fondu de changement de moteur
    float engineFadeStep = 0.001f;
    Svf::Coeffs highCutCoeffs;
    std::array<Svf, 2> highCut;

    static constexpr int controlInterval = 32;
};
