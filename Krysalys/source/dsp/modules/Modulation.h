#pragma once

#include "../EffectModule.h"

#include <vector>

// Catalogue v9 §16, module 4 (Modulation) : UN module pour Tremolo (volume), Vibrato (hauteur) et Auto Pan (stéréo),
// au choix par le réglage Type. Un LFO commun : formes Sine, Triangle, Square (bords adoucis), Saw (rampe descendante),
// Random (valeurs au hasard, enchaînées en douceur) ; vitesse libre en Hz ou calée sur le tempo (1/16 à 1 mesure).
//   Tremolo  : gain = 1 - Depth x (1 - lfo) ; Stereo décale le LFO de droite (tremolo qui tourne).
//   Vibrato  : ligne de 3,5 ms balayée de ± 3 ms x Depth (wet seul : Mix 100 % par défaut dans ses modes).
//   Auto Pan : loi linéaire à somme constante (L + R ne bouge pas : sommation mono intacte).
class Modulation : public EffectModule
{
public:
    Modulation();

    void setTransport (const TransportInfo& newTransport) noexcept override { transport = newTransport; }

    enum Type { tremolo, vibrato, autoPan };
    enum Wave { sine, triangle, square, saw, random };

    static const juce::StringArray& rateNames();

    // Forme du LFO, 0..1, à la phase p (0..1). Random : valeurs a -> b, enchaînées en cosinus.
    static float wave (int shape, float p, float randomFrom, float randomTo) noexcept;

protected:
    void addModuleParameters (juce::AudioProcessorParameterGroup& group) override;
    void attachModule (juce::AudioProcessorValueTreeState& apvts) override;
    void prepareModule (const juce::dsp::ProcessSpec& spec) override;
    void processWet (juce::dsp::AudioBlock<float> block) noexcept override;
    void resetModule() noexcept override;

private:
    double cycleBeats() const noexcept;  // 0 = vitesse libre (Hz)
    float depthTarget() const noexcept;
    float readLine (int channel, float delaySamples) const noexcept;

    std::atomic<float>* typeParam = nullptr;
    std::atomic<float>* waveParam = nullptr;
    std::atomic<float>* syncParam = nullptr;
    std::atomic<float>* rateParam = nullptr;
    std::atomic<float>* depthParam = nullptr;
    std::atomic<float>* stereoParam = nullptr;

    TransportInfo transport;
    double sampleRate = 44100.0;
    double phase = 0.0, lastBpm = 120.0;
    juce::SmoothedValue<float> depth, stereo, rate;
    float randomFrom = 0.5f, randomTo = 0.5f;
    juce::Random randomSource { 0x5eed };
    float squareSmooth = 1.0f;  // lissage des bords du carré (coefficient d'un pôle)
    float shaped[2] { 1.0f, 1.0f };

    // Changer de Type (ex. preset Tremolo -> Vibrato) : fondu de 20 ms entre l'ancien et le nouveau traitement.
    int currentType = 0, previousType = 0;
    float typeFade = 1.0f, typeFadeStep = 0.01f;
    int currentWave = 0, previousWave = 0;
    float waveFade = 1.0f, waveFadeStep = 0.01f;

    std::vector<float> line;  // vibrato : deux canaux à la suite
    int lineSize = 1, lineMask = 0, writePos = 0;
};
