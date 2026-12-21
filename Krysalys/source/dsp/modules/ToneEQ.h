#pragma once

#include "../EffectModule.h"

#include <array>

// EQ simple : low shelf, cloche de médiums, high shelf, tilt autour de 1 kHz,
// et un filtre « DJ » sur un seul knob (à gauche passe-bas, à droite passe-haut, au milieu éteint).
// C'est lui qui fait les presets « Dark » ou « Airy ».
// Brief v12 §4.2 : gains jusqu'à ±24 dB, filtre en 12 ou 24 dB/oct, mode Extreme, macro Shine de « subtil » à
// « radical » ; compensation de niveau (le gain moyen de la courbe est retiré) et limiteur doux en sortie.
class ToneEQ : public EffectModule
{
public:
    ToneEQ();

protected:
    void addModuleParameters (juce::AudioProcessorParameterGroup& group) override;
    void attachModule (juce::AudioProcessorValueTreeState& apvts) override;
    void prepareModule (const juce::dsp::ProcessSpec& spec) override;
    void processWet (juce::dsp::AudioBlock<float> block) noexcept override;
    void resetModule() noexcept override;

private:
    // Filtre d'état variable (forme de Simper) : une seule structure pour shelf, cloche, passe-bas, passe-haut,
    // et qui reste propre quand ses réglages bougent.
    struct Coeffs
    {
        float a1 = 1.0f, a2 = 0.0f, a3 = 0.0f;
        float m0 = 1.0f, m1 = 0.0f, m2 = 0.0f;

        // Pas d'interpolation vers une cible en n échantillons, et application d'un pas.
        static Coeffs stepTowards (const Coeffs& from, const Coeffs& to, float n) noexcept
        {
            return { (to.a1 - from.a1) / n, (to.a2 - from.a2) / n, (to.a3 - from.a3) / n,
                     (to.m0 - from.m0) / n, (to.m1 - from.m1) / n, (to.m2 - from.m2) / n };
        }

        void add (const Coeffs& d) noexcept
        {
            a1 += d.a1; a2 += d.a2; a3 += d.a3;
            m0 += d.m0; m1 += d.m1; m2 += d.m2;
        }
    };

    struct State
    {
        float ic1 = 0.0f, ic2 = 0.0f;

        float process (float v0, const Coeffs& c) noexcept
        {
            const auto v3 = v0 - ic2;
            const auto v1 = c.a1 * ic1 + c.a2 * v3;
            const auto v2 = ic2 + c.a2 * ic1 + c.a3 * v3;
            ic1 = 2.0f * v1 - ic1;
            ic2 = 2.0f * v2 - ic2;
            return c.m0 * v0 + c.m1 * v1 + c.m2 * v2;
        }
    };

    // lowPass2 / highPass2 : second étage du filtre en 24 dB/oct (transparent en 12 dB/oct).
    enum Band { lowShelf, bell, highShelf, tilt, lowPass, highPass, lowPass2, highPass2, numBands };

    using BandCoeffs = std::array<Coeffs, numBands>;

    // Aigus et pente effectifs : réglages avancés + macro Shine.
    float shineHighDb() const noexcept;
    float shineTiltDb() const noexcept;
    float shineAmount() const noexcept;  // -1..1, course non linéaire

    // Calcule les coefficients pour les valeurs actuelles des lissages.
    void computeCoeffs (BandCoeffs& out, float& makeUp) const noexcept;

    std::atomic<float>* lowParam = nullptr;
    std::atomic<float>* lowFreqParam = nullptr;
    std::atomic<float>* midParam = nullptr;
    std::atomic<float>* midFreqParam = nullptr;
    std::atomic<float>* highParam = nullptr;
    std::atomic<float>* highFreqParam = nullptr;
    std::atomic<float>* tiltParam = nullptr;
    std::atomic<float>* filterParam = nullptr;
    std::atomic<float>* slopeParam = nullptr;

    juce::SmoothedValue<float> lowDb, midDb, highDb, tiltDb, filter, slope;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> lowHz { 150.0f }, midHz { 1000.0f }, highHz { 7000.0f };

    // Quand un réglage bouge, les coefficients glissent échantillon par échantillon vers leur cible :
    // pas d'effet d'escalier (« zipper ») en tournant un knob.
    BandCoeffs coeffs, coeffSteps;
    std::array<std::array<State, numBands>, 2> states;
    float makeUpGain = 1.0f, makeUpStep = 0.0f;  // compensation de niveau (tilt compris)

    double sampleRate = 44100.0;
};
