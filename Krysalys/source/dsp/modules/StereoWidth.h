#pragma once

#include "../EffectModule.h"
#include "../core/Svf.h"

#include <array>
#include <vector>

// Catalogue v9 §16, module 9 (Space) : rétrécir / élargir l'image stéréo, Mono Maker intégré, largeur des aigus à part.
// Tout passe par mid / side : M = (L + R) / 2 reste intact, seul S change. La somme mono (L + R) / 2 est donc
// EXACTEMENT celle de l'entrée, quels que soient les réglages (Balance mise à part) : jamais d'annulation.
// Spread élargit aussi une source mono : un side synthétique tiré du mid (retardé de 9 ms, sans les graves), ajouté
// à gauche et retiré à droite, qui disparaît donc dans la somme mono.
// Level (v0.11, repris de Stereo Width de la suite) : élargir monte le niveau perçu. Sur Match, un gain lent (± 6 dB)
// ramène la puissance de sortie à celle de l'entrée. Sur Off (défaut), le traitement est inchangé.
class StereoWidth : public EffectModule
{
public:
    StereoWidth();

    static constexpr float maxWidthPercent = 250.0f;
    static constexpr float monoOffBelowHz = 20.0f;  // Bass mono sous 20 Hz = coupé

protected:
    void addModuleParameters (juce::AudioProcessorParameterGroup& group) override;
    void attachModule (juce::AudioProcessorValueTreeState& apvts) override;
    void prepareModule (const juce::dsp::ProcessSpec& spec) override;
    void processWet (juce::dsp::AudioBlock<float> block) noexcept override;
    void resetModule() noexcept override;

private:
    void processWidth (juce::dsp::AudioBlock<float> block) noexcept;
    float macroFactor() const noexcept { return 2.0f * getMacro(); }  // 0 = mono, 0,5 = tel quel, 1 = x 2
    float sideGainTarget() const noexcept;
    float highGainTarget() const noexcept;
    float spreadTarget() const noexcept;

    std::atomic<float>* widthParam = nullptr;
    std::atomic<float>* spreadParam = nullptr;
    std::atomic<float>* highWidthParam = nullptr;
    std::atomic<float>* splitParam = nullptr;
    std::atomic<float>* bassMonoParam = nullptr;
    std::atomic<float>* balanceParam = nullptr;
    std::atomic<float>* levelParam = nullptr;

    double sampleRate = 44100.0;
    juce::SmoothedValue<float> sideGain, highGain, spread, monoAmount, balance;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> splitHz { 2500.0f }, monoHz { 120.0f };
    Svf::Coeffs splitCoeffs, monoCoeffs, spreadCoeffs;
    Svf highShelf, spreadHighPass;
    std::array<Svf, 2> monoHighPass;  // deux passe-haut 12 dB / octave en cascade : 24 dB / octave (Linkwitz-Riley)

    // Ligne à retard du mid pour Spread (9 ms), en puissance de deux.
    std::vector<float> spreadLine;
    int spreadMask = 0, spreadPos = 0, spreadDelay = 1;

    // Level Match : puissances moyennes (400 ms) avant et après, gain lissé sur 200 ms.
    float powerTau = 1.0f, inPower = 0.0f, outPower = 0.0f;
    juce::SmoothedValue<float> levelGain { 1.0f };

    static constexpr int controlInterval = 32;
};
