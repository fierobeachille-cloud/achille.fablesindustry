#pragma once

#include "../EffectModule.h"

// Catalogue v9 §16, module 6 (Modulation) : pumping / sidechain rythmique, sans compresseur. Le volume plonge au début de
// chaque division (calée sur le tempo de l'hôte) puis remonte selon une courbe. Rien n'écoute le signal : la forme est
// la même quel que soit le son, comme un sidechain sur un kick en noires.
//   gain = 1 - Depth x (1 - courbe (p)),  p = position dans la division (0 au temps, 1 à la fin)
// Courbes (réglage Shape) : Exponential (tension réglable), Sine, Square. Release = part de la division pendant laquelle
// le volume remonte ; après, il reste à 1. Lissage de 1,5 ms sur le gain : jamais de clic, même en Square.
// À l'arrêt de l'hôte, le Pumper continue sur sa propre horloge (au dernier tempo connu) : on l'entend en réglant.
class Pumper : public EffectModule
{
public:
    Pumper();

    void setTransport (const TransportInfo& newTransport) noexcept override { transport = newTransport; }

    static const juce::StringArray& divisionNames();
    static const juce::StringArray& shapeNames();

    // Courbe de remontée, 0..1 (0 = au plus bas, 1 = volume plein), pour une position x (0..1) dans la remontée.
    static float curve (int shape, float tension, float x) noexcept;

protected:
    void addModuleParameters (juce::AudioProcessorParameterGroup& group) override;
    void attachModule (juce::AudioProcessorValueTreeState& apvts) override;
    void prepareModule (const juce::dsp::ProcessSpec& spec) override;
    void processWet (juce::dsp::AudioBlock<float> block) noexcept override;
    void resetModule() noexcept override;

private:
    double divisionBeats() const noexcept;
    float depthTarget() const noexcept;  // 0..1, macro comprise

    std::atomic<float>* divisionParam = nullptr;
    std::atomic<float>* depthParam = nullptr;
    std::atomic<float>* releaseParam = nullptr;
    std::atomic<float>* shapeParam = nullptr;
    std::atomic<float>* tensionParam = nullptr;
    std::atomic<float>* offsetParam = nullptr;

    TransportInfo transport;
    double sampleRate = 44100.0;
    double beatPosition = 0.0;  // horloge interne (noires), recalée sur l'hôte quand il joue
    double lastBpm = 120.0;
    float gain = 1.0f, gainCoeff = 0.01f, target = 1.0f;
    double lastPhase = 0.0;
    juce::SmoothedValue<float> depth, release, tension, offset;
};
