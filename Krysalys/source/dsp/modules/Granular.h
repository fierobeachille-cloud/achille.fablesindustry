#pragma once

#include "../EffectModule.h"
#include "../core/CaptureBuffer.h"

#include <array>

// Catalogue v9 §16, module 15 (Creative) : granulateur de texture. Le son des dernières secondes est gardé dans le
// tampon de capture commun ; des grains (fenêtre de Hann, 10 à 500 ms) y sont relus à un rythme réglable (Density),
// à une distance réglable du présent (Position), dispersés au hasard (Spray), transposés (Pitch, plus un hasard de
// hauteur et des octaves), parfois à l'envers (Reverse), placés dans l'image au hasard (Width). Freeze arrête la
// capture : les grains tournent sur un instant figé. 32 grains au plus ; le niveau est normalisé par le nombre de grains
// qui se chevauchent.
class Granular : public EffectModule
{
public:
    Granular();

    static constexpr int maxGrains = 32;
    static constexpr double captureSeconds = 4.0;

    double getTailSeconds() const noexcept override { return 3.0; }

protected:
    void addModuleParameters (juce::AudioProcessorParameterGroup& group) override;
    void attachModule (juce::AudioProcessorValueTreeState& apvts) override;
    void prepareModule (const juce::dsp::ProcessSpec& spec) override;
    void processWet (juce::dsp::AudioBlock<float> block) noexcept override;
    void resetModule() noexcept override;
    float getDefaultMix() const noexcept override { return 60.0f; }
    MixLaw getMixLaw() const noexcept override { return MixLaw::equalPower; }

private:
    struct Grain
    {
        bool active = false;
        double delay = 0.0;      // distance au présent (échantillons) de la lecture
        double delayStep = 0.0;  // variation par échantillon : (1 - vitesse) en avant, (1 + vitesse) à l'envers
        int length = 1, age = 0;
        float gainL = 0.0f, gainR = 0.0f;
    };

    void startGrain (float chaos) noexcept;  // chaos : -1..1 (macro Chaos, 0 au milieu)

    std::atomic<float>* sizeParam = nullptr;
    std::atomic<float>* densityParam = nullptr;
    std::atomic<float>* positionParam = nullptr;
    std::atomic<float>* sprayParam = nullptr;
    std::atomic<float>* pitchParam = nullptr;
    std::atomic<float>* pitchSprayParam = nullptr;
    std::atomic<float>* octaveParam = nullptr;
    std::atomic<float>* reverseParam = nullptr;
    std::atomic<float>* widthParam = nullptr;
    std::atomic<float>* freezeParam = nullptr;

    double sampleRate = 44100.0;
    CaptureBuffer capture;
    std::array<Grain, maxGrains> grains {};
    double untilNextGrain = 0.0;
    juce::SmoothedValue<float> freezeAmount, normGain;
    juce::Random random { 0x6a1 };
};
