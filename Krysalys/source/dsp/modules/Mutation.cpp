#include "Mutation.h"
#include "../../ui/fables/FablesTheme.h"

#include "../ParamFormat.h"

namespace
{
    // Hasard déterministe (graine, génération, pas, tirage) -> 0..1. Même entrée = même nombre, partout.
    double random01 (juce::uint32 seed, juce::int64 generation, int step, int draw) noexcept
    {
        auto x = (juce::uint64) seed * 0xD1342543DE82EF95ull ^ (juce::uint64) generation * 0x9E3779B97F4A7C15ull
               ^ (juce::uint64) (step + 7) * 0xBF58476D1CE4E5B9ull ^ (juce::uint64) (draw + 3) * 0x94D049BB133111EBull;
        x ^= x >> 31;
        x *= 0xBF58476D1CE4E5B9ull;
        x ^= x >> 29;
        x *= 0x94D049BB133111EBull;
        x ^= x >> 32;
        return (double) (x >> 11) * (1.0 / 9007199254740992.0);
    }

    Mutation::Gene drawGene (juce::uint32 seed, juce::int64 generation, int step) noexcept
    {
        Mutation::Gene g;
        g.u = (float) random01 (seed, generation, step, 0);
        g.type = juce::jlimit (0, 5, (int) (random01 (seed, generation, step, 1) * 6.0));
        g.subdivisions = 2 + (int) (random01 (seed, generation, step, 2) * 3.0);
        return g;
    }

    constexpr std::array<int, 5> barsChoices { 0, 1, 2, 4, 8 };  // Evolve : Off, 1, 2, 4, 8 mesures
}

const std::array<SliceEngine::Glitch, 6>& Mutation::transformTypes()
{
    // numGlitches = silence (le pas se tait). Pas d'octave haute : le cocon descend, ralentit, se retourne.
    static const std::array<SliceEngine::Glitch, 6> types { SliceEngine::Glitch::reverse, SliceEngine::Glitch::halfSpeed,
                                                            SliceEngine::Glitch::tapeStop, SliceEngine::Glitch::stutter,
                                                            SliceEngine::Glitch::gate, SliceEngine::Glitch::numGlitches };
    return types;
}

Mutation::Mutation()
    : EffectModule ("mutation", "Mutation", Fables::mutation)
{
    auto mode = [] (float evolve, float changes, float division)
    {
        return std::vector<std::pair<juce::String, float>> {
            { "evolve", evolve }, { "changes", changes }, { "division", division }, { "mix", 100.0f } };
    };

    // Caractères (dans l'Advanced) : vitesse de l'évolution et finesse des pas. La graine n'est jamais touchée.
    declareModes ({
        { "Cocoon", mode (3.0f, 0.0f, 0.0f) },  // évolue lentement (toutes les 4 mesures), un pas à la fois
        { "Molt",   mode (1.0f, 1.0f, 0.0f) },  // mue à chaque mesure, deux pas à la fois
        { "Larva",  mode (2.0f, 0.0f, 1.0f) },  // croches, toutes les 2 mesures
        { "Fossil", mode (0.0f, 0.0f, 0.0f) },  // génome figé
    });
    declareModesInAdvanced();

    // Mutate : la part des pas transformés (0 % = cocon intact, le son d'origine).
    declareMacro ("Mutate");
    declareMainChoice ("evolve", 1, { 0, 1, 2, 3, 4 });
    declareCategory (ModuleCategory::creative, false);
    declareFeatured();  // panneau sous la fleur (22/10), activable en un clic

    declareGroup ("Evolution", { "mode", "evolve", "changes", "gene" });
    declareGroup ("Sound", { "division", "fade", "output", "mix" });
}

void Mutation::addModuleParameters (juce::AudioProcessorParameterGroup& group)
{
    addChoice (group, "evolve", "Evolve", { "Off", "1 Bar", "2 Bars", "4 Bars", "8 Bars" }, 2);
    addChoice (group, "changes", "Changes", { "1 step", "2 steps" }, 0);
    addKnob (group, "gene", "Gene", juce::NormalisableRange<float> (1.0f, 9999.0f, 1.0f), 1.0f,
             [] (float v) { return juce::String (juce::roundToInt (v)); });
    addChoice (group, "division", "Step", { "1/16", "1/8" }, 0);
    addKnob (group, "fade", "Fade", juce::NormalisableRange<float> (2.0f, 8.0f, 0.1f), 4.0f,
             [] (float v) { return juce::String (v, 1) + " ms"; });
    addKnob (group, "output", "Output", juce::NormalisableRange<float> (-12.0f, 12.0f, 0.1f), 0.0f, ParamFormat::db);
}

void Mutation::attachModule (juce::AudioProcessorValueTreeState& apvts)
{
    auto raw = [&] (const char* suffix) { return apvts.getRawParameterValue (paramId (suffix)); };
    evolveParam = raw ("evolve");
    changesParam = raw ("changes");
    geneParam = raw ("gene");
    divisionParam = raw ("division");
    fadeParam = raw ("fade");
    outputParam = raw ("output");
}

void Mutation::prepareModule (const juce::dsp::ProcessSpec& spec)
{
    // Une mesure (jusqu'à 8 noires) à 30 BPM, deux fois : le cocon et la mesure en cours.
    engine.prepare ((int) spec.numChannels, spec.sampleRate, 8.0, 30.0);
    outputGain.reset (spec.sampleRate, 0.05);
}

void Mutation::resetModule() noexcept
{
    engine.reset();  // sans hôte : le compteur de mesures repart de 0
    cachedGeneration = -1;
    displayGeneration.store (0, std::memory_order_relaxed);
    outputGain.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (outputParam->load()));
}

double Mutation::getTailSeconds() const noexcept
{
    return evolveParam != nullptr ? currentSettings().loopBeats * 60.0 / engine.getBpm() : 2.0;
}

SliceEngine::Settings Mutation::currentSettings() const noexcept
{
    SliceEngine::Settings s;
    s.loopBeats = juce::jmin (8.0, 4.0 * (double) juce::jlimit (1, 16, timeSigNumerator) / (double) juce::jlimit (1, 32, timeSigDenominator));
    const auto stepBeats = divisionParam->load() >= 0.5f ? 0.5 : 0.25;
    s.steps = juce::jlimit (1, maxSteps, juce::roundToInt (s.loopBeats / stepBeats));
    s.fadeMs = fadeParam->load();
    s.tapeStopLength = 0.85f;
    return s;
}

int Mutation::barsPerGeneration() const noexcept
{
    return barsChoices[(size_t) juce::jlimit (0, (int) barsChoices.size() - 1, (int) evolveParam->load())];
}

juce::int64 Mutation::generationAt (juce::int64 bar, int bars) noexcept
{
    if (bars <= 0 || bar < 0)
        return 0;

    return bar / bars;
}

void Mutation::buildGenome (juce::uint32 seed, int mutationsPerGeneration, juce::int64 generation, Genome& out) noexcept
{
    for (int step = 0; step < maxSteps; ++step)
        out[(size_t) step] = drawGene (seed, 0, step);

    // Chaque génération : K pas tirés au hasard reçoivent un nouveau gène ; tous les autres sont hérités.
    for (juce::int64 g = 1; g <= generation; ++g)
        for (int k = 0; k < juce::jlimit (1, 2, mutationsPerGeneration); ++k)
        {
            const auto step = juce::jlimit (0, maxSteps - 1, (int) (random01 (seed, g, -1, k) * maxSteps));
            out[(size_t) step] = drawGene (seed, g, step);
        }
}

const Mutation::Genome& Mutation::genomeFor (juce::int64 generation) noexcept
{
    const auto seed = (juce::uint32) juce::roundToInt (geneParam->load());
    const auto changes = changesParam->load() >= 0.5f ? 2 : 1;

    if (generation != cachedGeneration || seed != cachedSeed || changes != cachedChanges)
    {
        // Les générations se suivent : on mute à partir du génome en cache ; sinon (saut, graine changée) on rejoue
        // l'histoire depuis la génération 0. Le résultat est le même dans les deux cas.
        if (seed == cachedSeed && changes == cachedChanges && generation == cachedGeneration + 1 && cachedGeneration >= 0)
        {
            for (int k = 0; k < changes; ++k)
            {
                const auto step = juce::jlimit (0, maxSteps - 1, (int) (random01 (seed, generation, -1, k) * maxSteps));
                cachedGenome[(size_t) step] = drawGene (seed, generation, step);
            }
        }
        else
        {
            buildGenome (seed, changes, generation, cachedGenome);
        }

        cachedGeneration = generation;
        cachedSeed = seed;
        cachedChanges = changes;
    }

    return cachedGenome;
}

SliceEngine::Step Mutation::stepFor (const Genome& genome, int step, float mutate) noexcept
{
    SliceEngine::Step s;
    s.source = step;
    const auto& gene = genome[(size_t) juce::jlimit (0, maxSteps - 1, step)];

    if (gene.u >= mutate)
        return s;  // pas du cocon intact : son direct

    const auto type = transformTypes()[(size_t) juce::jlimit (0, 5, gene.type)];

    if (type == SliceEngine::Glitch::numGlitches)
    {
        s.kind = SliceEngine::Kind::rest;
        return s;
    }

    // Le même pas de la mesure précédente (le cocon), transformé.
    s.kind = SliceEngine::Kind::moved;
    s.glitch = type;
    s.subdivisions = gene.subdivisions;
    return s;
}

void Mutation::processWet (juce::dsp::AudioBlock<float> block) noexcept
{
    const auto settings = currentSettings();
    stepCount.store (settings.steps, std::memory_order_relaxed);
    const auto mutate = juce::jlimit (0.0f, 1.0f, getMacro());
    const auto bars = barsPerGeneration();

    engine.process (block, settings, [this, mutate, bars] (int step, juce::int64 loop)
    {
        return stepFor (genomeFor (generationAt (loop, bars)), step, mutate);
    });

    displayGeneration.store (generationAt (engine.getLoopIndex(), bars), std::memory_order_relaxed);

    outputGain.setTargetValue (juce::Decibels::decibelsToGain (outputParam->load()));

    if (outputGain.isSmoothing() || std::abs (outputGain.getTargetValue() - 1.0f) > 1.0e-6f)
        for (size_t i = 0; i < block.getNumSamples(); ++i)
        {
            const auto g = outputGain.getNextValue();

            for (size_t c = 0; c < block.getNumChannels(); ++c)
                block.getChannelPointer (c)[i] *= g;
        }
}
