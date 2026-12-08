#pragma once

#include "../EffectModule.h"

#include <array>

// Phaser (v13 P3, spec d'Anis §2) : chaîne de filtres passe-tout du 1er ordre balayée par un LFO sinusoïdal (Center en
// échelle log), feedback saturé en douceur (positif : chant, négatif : son creux), LFO droit décalé (Stereo).
// Modes Vintage (4 étages), Liquid (8), Resonant (12). Modèle Amount : Mix x a^0,85, Depth x (0,55 + 0,45 a),
// Feedback x (0,70 + 0,30 a), polarité gardée. Advanced = Rate, Depth, Center, Stages (4/6/8/12), Feedback ±70 %,
// Stereo, Mix, Output. Classe et id « phaser » inchangés (projets et presets existants).
// Le Mix est linéaire : c'est le mélange dry + wet à 50 % qui creuse les encoches du phaser
// (le niveau moyen est compensé par la loi de mélange « phaseCancel »).
class VintagePhaser : public EffectModule
{
public:
    VintagePhaser();

    static constexpr int maxStages = 12;
    static constexpr int numTaps = 4;  // sorties après 4, 6, 8 et 12 étages

protected:
    void addModuleParameters (juce::AudioProcessorParameterGroup& group) override;
    void attachModule (juce::AudioProcessorValueTreeState& apvts) override;
    void prepareModule (const juce::dsp::ProcessSpec& spec) override;
    void processWet (juce::dsp::AudioBlock<float> block) noexcept override;
    void resetModule() noexcept override;
    float getDefaultMix() const noexcept override { return 50.0f; }
    MixLaw getMixLaw() const noexcept override { return MixLaw::phaseCancel; }

private:
    struct Channel
    {
        std::array<float, maxStages> state {};
        float lastOut = 0.0f;
        float coeff = 0.0f;      // g / (1 + g) du passe-tout, interpolé entre deux points de contrôle
        float coeffStep = 0.0f;
    };

    float coeffFor (float lfo, float centreHz, float depthOctaves) const noexcept;

    // Cibles des lissages à partir des réglages avancés et d'Amount.
    void setTargets (bool immediately) noexcept;

    std::atomic<float>* stagesParam = nullptr;
    std::atomic<float>* rateParam = nullptr;
    std::atomic<float>* depthParam = nullptr;
    std::atomic<float>* feedbackParam = nullptr;
    std::atomic<float>* centreParam = nullptr;
    std::atomic<float>* stereoParam = nullptr;

    juce::SmoothedValue<float> depth, feedback, stereo;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> rateHz { 0.3f }, centreHz { 700.0f };

    std::array<Channel, 2> channels;
    std::array<float, numTaps> tapGains {};  // sorties après 4, 6, 8 et 12 étages, en fondu quand on change Stages

    double sampleRate = 44100.0;
    float lfoPhase = 0.0f;
    float tapCoeff = 0.001f;
    int controlCountdown = 0;
};
