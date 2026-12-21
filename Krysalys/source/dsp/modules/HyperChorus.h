#pragma once

#include "../EffectModule.h"

#include <array>

// Chorus (v13 P2, spec d'Anis §1) : 2, 4 ou 6 voix selon le mode (Classic, Wide, Ensemble), lignes à retard
// fractionnaires modulées par des LFO lents déphasés, placées dans l'image stéréo (Width). Modèle Amount : 0 % = sec
// exact, Mix x Amount^0,85, Depth x (0,5 + 0,5 Amount). Advanced = exactement Rate, Depth, Delay, Width, Mix, Low Cut,
// Output. Les anciens réglages (Feedback, Spread, Movement, High cut, Voices) restent des paramètres cachés, sans
// effet (compatibilité des projets) ; la brique « feedback vers flanger » reste dans le code derrière un drapeau.
// Classe et id inchangés (« chorus ») : les projets et presets existants se chargent.
class HyperChorus : public EffectModule
{
public:
    HyperChorus();

    static constexpr int maxVoices = 8;

protected:
    void addModuleParameters (juce::AudioProcessorParameterGroup& group) override;
    void attachModule (juce::AudioProcessorValueTreeState& apvts) override;
    void prepareModule (const juce::dsp::ProcessSpec& spec) override;
    void processWet (juce::dsp::AudioBlock<float> block) noexcept override;
    void resetModule() noexcept override;
    float getDefaultMix() const noexcept override { return 50.0f; }
    MixLaw getMixLaw() const noexcept override { return MixLaw::equalPower; }

private:
    // Filtre d'état variable (2 pôles, Q 0,707) pour Low cut / High cut.
    struct Svf
    {
        float ic1 = 0.0f, ic2 = 0.0f;

        void reset() noexcept { ic1 = ic2 = 0.0f; }

        // Renvoie le passe-bas (lowOut) et le passe-haut (valeur de retour).
        float process (float x, float a1, float a2, float a3, float k, float& lowOut) noexcept
        {
            const auto v3 = x - ic2;
            const auto v1 = a1 * ic1 + a2 * v3;
            const auto v2 = ic2 + a2 * ic1 + a3 * v3;
            ic1 = 2.0f * v1 - ic1;
            ic2 = 2.0f * v2 - ic2;
            lowOut = v2;
            return x - k * v1 - v2;
        }
    };

    struct FilterCoeffs
    {
        float a1 = 1.0f, a2 = 0.0f, a3 = 0.0f;
    };

    struct Voice
    {
        float lfoPhase = 0.0f;
        float panPhase = 0.0f;
        float gain = 0.0f;  // 0..1, fondu quand on passe de 4 à 8 voix

        // Valeurs en fin de tranche de contrôle précédente (interpolées dans la tranche suivante).
        float delay = 0.0f, gainL = 0.0f, gainR = 0.0f;
        bool started = false;
    };

    // Réglages, LFO et auto-pan recalculés tous les 16 échantillons.
    static constexpr int controlInterval = 16;

    FilterCoeffs makeCoeffs (float cutoffHz) const noexcept;
    float readLine (const float* line, int position, float delaySamples) const noexcept;

    std::atomic<float>* voicesParam = nullptr;
    std::atomic<float>* delayParam = nullptr;
    std::atomic<float>* depthParam = nullptr;
    std::atomic<float>* rateParam = nullptr;
    std::atomic<float>* feedbackParam = nullptr;
    std::atomic<float>* spreadParam = nullptr;
    std::atomic<float>* movementParam = nullptr;
    std::atomic<float>* lowCutParam = nullptr;
    std::atomic<float>* highCutParam = nullptr;
    std::atomic<float>* widthParam = nullptr;

    juce::SmoothedValue<float> delayMs, depth, feedback, spread, movement;  // spread = Width (0..1)
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> rateHz { 0.5f }, lowCutHz { 20.0f }, highCutHz { 20000.0f };

    std::array<Voice, maxVoices> voices;
    std::vector<float> lines;  // maxVoices lignes de lineSize échantillons, à la suite
    int lineSize = 0;
    int lineMask = 0;
    int writePos = 0;

    std::array<Svf, 2> lowCutFilters, highCutFilters;
    FilterCoeffs lowCutCoeffs, highCutCoeffs;

    double sampleRate = 44100.0;
    float voiceGainCoeff = 0.001f;
    float voiceFadePerInterval = 0.016f;
};
