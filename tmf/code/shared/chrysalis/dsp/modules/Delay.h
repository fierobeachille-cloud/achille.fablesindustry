#pragma once

#include "../EffectModule.h"
#include "../core/CaptureBuffer.h"
#include "../core/Svf.h"

#include <array>

// Delay (v13 P5, spec d'Anis §5). Deux couleurs : Clean (numérique, net, sans modulation de hauteur) et Vintage (bande :
// répétitions filtrées et légèrement saturées, wow / flutter très subtil, temps qui glisse). Indépendamment de la couleur,
// un état spatial à trois positions : Mono (répétitions au centre, niveau normalisé), Stereo (Spread : micro-décalage
// G / D jusqu'à 10 ms) et Ping Pong (recirculation croisée, alternance G / D même sur une source mono).
// Temps toujours au tempo de l'hôte (divisions 1/32 à 1/1, boutons T et D) ; sans tempo : la dernière valeur valide, sinon
// 120 BPM. Au-delà de 12 s (ex. 1/1 pointée sous 30 BPM), le temps est divisé par deux jusqu'à tenir : il reste sur la
// grille, jamais tronqué en silence. Ducking (interrupteur + Amount) : les échos baissent tant que l'entrée joue, après la
// boucle. Modèle Amount : Mix x a^0,85, Feedback x (0,75 + 0,25 a).
// Le feedback est plafonné (90 % -> 0,855) et la saturation n'amplifie jamais : pas d'auto-oscillation.
class Delay : public EffectModule
{
public:
    Delay();

    void setTransport (const TransportInfo& newTransport) noexcept override;
    double getTailSeconds() const noexcept override { return 10.0; }

    static juce::StringArray divisionNames();

    // Durée d'une division en noires (1/32 = 0,125 ... 1/1 = 4).
    static double divisionBeats (int division) noexcept;

    static constexpr double maxDelaySeconds = 12.0;

protected:
    void addModuleParameters (juce::AudioProcessorParameterGroup& group) override;
    void attachModule (juce::AudioProcessorValueTreeState& apvts) override;
    void prepareModule (const juce::dsp::ProcessSpec& spec) override;
    void processWet (juce::dsp::AudioBlock<float> block) noexcept override;
    void resetModule() noexcept override;
    float getDefaultMix() const noexcept override { return 35.0f; }
    MixLaw getMixLaw() const noexcept override { return MixLaw::equalPower; }

private:
    double targetDelaySamples() const noexcept;
    float feedbackTarget() const noexcept;
    bool isVintage() const noexcept;

    std::atomic<float>* modeParam = nullptr;
    std::atomic<float>* divisionParam = nullptr;
    std::atomic<float>* tripletParam = nullptr;
    std::atomic<float>* dottedParam = nullptr;
    std::atomic<float>* feedbackParam = nullptr;
    std::atomic<float>* spaceParam = nullptr;
    std::atomic<float>* spreadParam = nullptr;
    std::atomic<float>* lowCutParam = nullptr;
    std::atomic<float>* highCutParam = nullptr;
    std::atomic<float>* duckingParam = nullptr;
    std::atomic<float>* duckParam = nullptr;

    double sampleRate = 44100.0;
    double lastBpm = 120.0;  // dernier tempo valide de l'hôte (120 BPM tant qu'il n'en a donné aucun)
    TransportInfo transport;
    CaptureBuffer line;

    // Clean : fondu entre l'ancienne et la nouvelle lecture (la hauteur ne bouge pas). Vintage : le temps glisse.
    double currentDelay = 0.0, nextDelay = 0.0;
    double fadePosition = 0.0, fadeStep = 0.0;
    bool fading = false;
    double glideCoeff = 0.0;

    juce::SmoothedValue<float> feedback, spread, pingPongAmount, monoAmount, vintageAmount, duckAmount;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> lowCutHz { 20.0f }, highCutHz { 20000.0f };
    Svf::Coeffs lowCutCoeffs, highCutCoeffs;
    std::array<Svf, 2> lowCut, highCut;

    float wowPhase = 0.0f, flutterPhase = 0.0f;
    float envelope = 0.0f, envAttack = 0.0f, envRelease = 0.0f;

    static constexpr int controlInterval = 32;
};
