#pragma once

#include "../EffectModule.h"
#include "../core/Svf.h"

#include <array>
#include <vector>

// Flanger (v13 P4, spec d'Anis §3) : une ligne à retard très courte par canal (Delay 0,25 à 6 ms, jamais sous 0,1 ms),
// balayée par un LFO sinusoïdal, avec réinjection signée (Feedback ±70 %) amortie par un passe-bas interne fixe et bornée
// par une saturation douce : jamais d'auto-oscillation qui s'emballe. Modes Smooth, Vortex (ex-Jet), Metallic.
// Modèle Amount : Mix x a^0,85, Depth x (0,5 + 0,5 a), Feedback x (0,75 + 0,25 a), polarité gardée.
// Ids gardés pour les projets : « manual » = Delay, « feedback » = Feedback ; Damping et Shape restent des paramètres
// cachés sans effet.
// Le wet est le signal retardé seul : c'est le Mix (linéaire, 50 % par défaut) qui creuse le peigne en le mêlant au
// signal sec. LFO décalé entre gauche et droite (Stereo) : le peigne tourne dans l'espace.
class Flanger : public EffectModule
{
public:
    Flanger();

    static constexpr double maxDelayMs = 14.0;

protected:
    void addModuleParameters (juce::AudioProcessorParameterGroup& group) override;
    void attachModule (juce::AudioProcessorValueTreeState& apvts) override;
    void prepareModule (const juce::dsp::ProcessSpec& spec) override;
    void processWet (juce::dsp::AudioBlock<float> block) noexcept override;
    void resetModule() noexcept override;
    float getDefaultMix() const noexcept override { return 50.0f; }
    // Le peigne fait perdre en moyenne 3 dB à 50 % : loi du Phaser, niveau moyen compensé (Q7).
    MixLaw getMixLaw() const noexcept override { return MixLaw::phaseCancel; }

private:
    float feedbackTarget() const noexcept;  // -0,7..0,7, Amount compris
    float depthTarget() const noexcept;     // 0..1, Amount compris
    float readLine (int channel, float delaySamples) const noexcept;

    std::atomic<float>* rateParam = nullptr;
    std::atomic<float>* depthParam = nullptr;
    std::atomic<float>* manualParam = nullptr;
    std::atomic<float>* feedbackParam = nullptr;
    std::atomic<float>* stereoParam = nullptr;
    std::atomic<float>* dampingParam = nullptr;
    std::atomic<float>* shapeParam = nullptr;

    double sampleRate = 44100.0;
    juce::SmoothedValue<float> rate, depth, feedback, stereo;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> manualMs { 2.0f };
    Svf::Coeffs dampingCoeffs;
    std::array<Svf, 2> damping;
    std::array<float, 2> lastOut {};
    float lfoPhase = 0.0f;

    std::vector<float> line;  // deux canaux à la suite, chacun de lineSize échantillons
    int lineSize = 1, lineMask = 0, writePos = 0;

    static constexpr int controlInterval = 32;
};
