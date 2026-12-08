#pragma once

#include "../EffectModule.h"
#include "../core/SliceEngine.h"

#include <array>

// Brief v14 §5, concept B « Génétique » (docs/MUTATION-concepts.md) : la mesure précédente (« le cocon ») est rejouée
// découpée en pas, où certains pas sont transformés (à l'envers, une octave plus bas, ralenti jusqu'à l'arrêt, répété,
// coupé, ou en silence). Ce motif de transformations est un génome : il se répète à l'identique (il groove), et à
// chaque génération (toutes les 1, 2, 4 ou 8 mesures : Evolve) 1 ou 2 pas mutent, le reste est hérité.
// Le génome d'une génération est calculé à partir de la graine (Gene) et du numéro de génération, lui-même tiré de la
// position dans le morceau : un retour au début, un saut ou un rendu hors-ligne redonnent exactement le même motif.
// Même moteur que Splinter (SliceEngine) : latence 0, pas non transformés = son direct (Mutate 0 % = sec), fondus.
class Mutation : public EffectModule, public StepActivitySource
{
public:
    Mutation();

    void setTransport (const TransportInfo& newTransport) noexcept override
    {
        engine.setTransport (newTransport);
        timeSigNumerator = newTransport.timeSigNumerator;
        timeSigDenominator = newTransport.timeSigDenominator;
    }

    double getTailSeconds() const noexcept override;

    // Un gène par pas : transformé si u < Mutate ; type de transformation et nombre de sous-pas.
    struct Gene
    {
        float u = 1.0f;
        int type = 0;          // index dans transformTypes()
        int subdivisions = 2;  // stutter
    };

    static constexpr int maxSteps = 32;  // une mesure en 1/16 (ou en 1/8 sur des mesures longues)
    using Genome = std::array<Gene, (size_t) maxSteps>;

    // Génome de la génération donnée : génération 0 tirée de la graine, puis K pas re-tirés à chaque génération.
    static void buildGenome (juce::uint32 seed, int mutationsPerGeneration, juce::int64 generation, Genome& out) noexcept;

    // Ce que joue un pas pour un génome et une dose de Mutate (fonction pure).
    static SliceEngine::Step stepFor (const Genome& genome, int step, float mutate) noexcept;

    // Génération à la mesure donnée (Evolve : 0 = figé, sinon 1, 2, 4 ou 8 mesures par génération).
    static juce::int64 generationAt (juce::int64 bar, int barsPerGeneration) noexcept;

    int getActiveStep() const noexcept override { return engine.getActiveStep(); }
    int getActiveKind() const noexcept override { return engine.getActiveKind(); }
    int getStepCount() const noexcept override { return stepCount.load (std::memory_order_relaxed); }

    static const std::array<SliceEngine::Glitch, 6>& transformTypes();

    // Génération en cours de lecture (écrite par le thread audio, lue par l'hélice de l'interface).
    juce::int64 getDisplayGeneration() const noexcept { return displayGeneration.load (std::memory_order_relaxed); }

protected:
    void addModuleParameters (juce::AudioProcessorParameterGroup& group) override;
    void attachModule (juce::AudioProcessorValueTreeState& apvts) override;
    void prepareModule (const juce::dsp::ProcessSpec& spec) override;
    void processWet (juce::dsp::AudioBlock<float> block) noexcept override;
    void resetModule() noexcept override;
    float getDefaultMix() const noexcept override { return 100.0f; }

private:
    SliceEngine::Settings currentSettings() const noexcept;
    int barsPerGeneration() const noexcept;
    const Genome& genomeFor (juce::int64 generation) noexcept;  // cache (thread audio)

    std::atomic<float>* evolveParam = nullptr;
    std::atomic<float>* changesParam = nullptr;
    std::atomic<float>* geneParam = nullptr;
    std::atomic<float>* divisionParam = nullptr;
    std::atomic<float>* fadeParam = nullptr;
    std::atomic<float>* outputParam = nullptr;

    SliceEngine engine;
    juce::SmoothedValue<float> outputGain { 1.0f };
    std::atomic<int> stepCount { 16 };
    std::atomic<juce::int64> displayGeneration { 0 };
    int timeSigNumerator = 4, timeSigDenominator = 4;

    Genome cachedGenome {};
    juce::int64 cachedGeneration = -1;
    juce::uint32 cachedSeed = 0;
    int cachedChanges = 0;
};
