#pragma once

#include "../EffectModule.h"
#include "../core/Svf.h"

#include <array>
#include <vector>

// Catalogue v9 §16, module 13 (Color) : Lo-Fi / Worn, les défauts des supports (vieillissement et instabilité, pas de
// saturation en soi). Tout se combine :
//   Wow / Flutter : hauteur qui ondule (ligne à retard modulée, lent à 0,5 Hz, rapide à 7 Hz, avec un peu de hasard) ;
//   Age : bande passante qui se resserre (passe-haut et passe-bas qui se rapprochent) + Drive de bande léger ;
//   Noise : souffle (bruit filtré) ; Crackle : craquements de vinyle (impulsions au hasard, de tailles variées) ;
//   Dropouts : trous de niveau au hasard (bande abîmée), avec des bords doux.
// Souffle et craquements suivent le niveau de l'entrée (montée 10 ms, retombée 0,25 s) : sans musique, plus de bruit,
// silence = silence (et l'hôte peut couper le plugin après la queue de 2 s).
class LoFi : public EffectModule
{
public:
    LoFi();

    double getTailSeconds() const noexcept override { return 2.0; }

protected:
    void addModuleParameters (juce::AudioProcessorParameterGroup& group) override;
    void attachModule (juce::AudioProcessorValueTreeState& apvts) override;
    void prepareModule (const juce::dsp::ProcessSpec& spec) override;
    void processWet (juce::dsp::AudioBlock<float> block) noexcept override;
    void resetModule() noexcept override;

private:
    float wear (float percent) const noexcept;  // réglage x macro Wear (0..1)
    float readLine (int channel, float delaySamples) const noexcept;

    std::atomic<float>* wowParam = nullptr;
    std::atomic<float>* flutterParam = nullptr;
    std::atomic<float>* ageParam = nullptr;
    std::atomic<float>* driveParam = nullptr;
    std::atomic<float>* noiseParam = nullptr;
    std::atomic<float>* crackleParam = nullptr;
    std::atomic<float>* dropoutParam = nullptr;

    double sampleRate = 44100.0;
    juce::SmoothedValue<float> wow, flutter, age, drive, noise, crackle, dropout;
    Svf::Coeffs lowCoeffs, highCoeffs, hissCoeffs;
    std::array<Svf, 2> lowPass, highPass, hissFilter;
    float wowPhase = 0.0f, flutterPhase = 0.0f, wowDrift = 0.0f, wowDriftTarget = 0.0f;
    float envelope = 0.0f, attackCoeff = 0.01f, releaseCoeff = 0.0001f;
    float crackleLevel = 0.0f, crackleDecay = 0.9f;  // craquement en cours (décroît vite)
    float dropGain = 1.0f, dropTarget = 1.0f, dropCoeff = 0.001f;
    int dropRemaining = 0;
    juce::Random random { 0x10f1 };

    std::vector<float> line;
    int lineSize = 1, lineMask = 0, writePos = 0;

    static constexpr int controlInterval = 32;
};
