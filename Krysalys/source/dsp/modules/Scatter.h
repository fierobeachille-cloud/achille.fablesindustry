#pragma once

#include "../EffectModule.h"
#include "../core/SliceEngine.h"

#include <array>

// Brief v14 §4 : séquenceur de tranches aléatoire. L'audio entrant est enregistré en continu sur la grille de l'hôte
// (boucle de 1 ou 2 mesures), découpé en pas (1/4 à 1/32, T = triolets), et une part des pas (Amount) joue une autre
// tranche récente : déplacée, répétée (stutter simple) ou mise en silence. Le motif vient d'une graine : même graine =
// même motif, à chaque lecture et à chaque rendu. RANDOMIZE tire une nouvelle graine.
// CHAOS (éteint par défaut) : une partie des pas touchés (Chaos Amount) reçoit en plus une transformation, tirée avec
// la même graine : tape stop, reverse, stutter rapide, demi-vitesse, octave haute, gate. Sans CHAOS : aucun glitch.
// Inspiration de concept (séquenceur de pas qui réarrange l'audio entrant) ; ni code, ni structure, ni noms repris.
// Latence 0 : un pas non touché est le son direct ; Amount 0 % = signal sec. Moteur partagé avec Mutation.
class Scatter : public EffectModule, public StepActivitySource
{
public:
    Scatter();

    void setTransport (const TransportInfo& newTransport) noexcept override
    {
        engine.setTransport (newTransport);
        timeSigNumerator = newTransport.timeSigNumerator;
        timeSigDenominator = newTransport.timeSigDenominator;
    }
    double getTailSeconds() const noexcept override;

    static const juce::StringArray& divisionNames();

    // Réglages du motif (lus une fois par bloc) et décision d'un pas : fonction pure, testable sans audio.
    struct Pattern
    {
        juce::uint32 seed = 1;
        float amount = 0.5f, rest = 0.1f, repeat = 0.25f;
        bool redrawEachLoop = false;
        bool chaos = false;
        float chaosAmount = 0.35f;
        std::array<bool, (size_t) SliceEngine::Glitch::numGlitches> enabled {};  // types de glitch autorisés
        int steps = 16;
    };

    static SliceEngine::Step decide (const Pattern& pattern, int step, juce::int64 loop) noexcept;

    // Interface : pas en cours et sa nature (jauge d'activité), nombre de pas de la boucle.
    int getActiveStep() const noexcept override { return engine.getActiveStep(); }
    int getActiveKind() const noexcept override { return engine.getActiveKind(); }
    int getStepCount() const noexcept override { return stepCount.load (std::memory_order_relaxed); }

    static constexpr const char* glitchSuffixes[] { "", "chaos_tapestop", "chaos_reverse", "chaos_stutter",
                                                    "chaos_half", "chaos_up", "chaos_gate" };

protected:
    void addModuleParameters (juce::AudioProcessorParameterGroup& group) override;
    void attachModule (juce::AudioProcessorValueTreeState& apvts) override;
    void prepareModule (const juce::dsp::ProcessSpec& spec) override;
    void processWet (juce::dsp::AudioBlock<float> block) noexcept override;
    void resetModule() noexcept override;
    float getDefaultMix() const noexcept override { return 100.0f; }

private:
    SliceEngine::Settings currentSettings() const noexcept;
    Pattern currentPattern (int steps) const noexcept;

    std::atomic<float>* divisionParam = nullptr;
    std::atomic<float>* tripletParam = nullptr;
    std::atomic<float>* lengthParam = nullptr;
    std::atomic<float>* swingParam = nullptr;
    std::atomic<float>* redrawParam = nullptr;
    std::atomic<float>* seedParam = nullptr;
    std::atomic<float>* restParam = nullptr;
    std::atomic<float>* repeatParam = nullptr;
    std::atomic<float>* chaosParam = nullptr;
    std::atomic<float>* chaosAmountParam = nullptr;
    std::atomic<float>* tapeLengthParam = nullptr;
    std::atomic<float>* fadeParam = nullptr;
    std::atomic<float>* outputParam = nullptr;
    std::array<std::atomic<float>*, (size_t) SliceEngine::Glitch::numGlitches> glitchParams {};

    SliceEngine engine;
    juce::SmoothedValue<float> outputGain { 1.0f };
    std::atomic<int> stepCount { 16 };
    int timeSigNumerator = 4, timeSigDenominator = 4;
};
