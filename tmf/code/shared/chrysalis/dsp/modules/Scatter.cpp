#include "Scatter.h"
#include "../../ui/fables/FablesTheme.h"

#include "../ParamFormat.h"

namespace
{
    // Pas en noires : 1/4, 1/8, 1/16, 1/32.
    constexpr std::array<double, 4> divisionBeats { 1.0, 0.5, 0.25, 0.125 };

    // Hasard déterministe : un nombre (0..1) par (graine, boucle, pas, tirage). Même entrée = même nombre, partout.
    double random01 (juce::uint32 seed, juce::int64 loop, int step, int draw) noexcept
    {
        auto x = (juce::uint64) seed * 0x9E3779B97F4A7C15ull ^ (juce::uint64) loop * 0xBF58476D1CE4E5B9ull
               ^ (juce::uint64) (step + 1) * 0x94D049BB133111EBull ^ (juce::uint64) (draw + 1) * 0xD6E8FEB86659FD93ull;
        x ^= x >> 30;
        x *= 0xBF58476D1CE4E5B9ull;
        x ^= x >> 27;
        x *= 0x94D049BB133111EBull;
        x ^= x >> 31;
        return (double) (x >> 11) * (1.0 / 9007199254740992.0);
    }

    juce::String percentText (float v) { return juce::String (juce::roundToInt (v)) + "%"; }
}

const juce::StringArray& Scatter::divisionNames()
{
    static const juce::StringArray names { "1/4", "1/8", "1/16", "1/32" };
    return names;
}

Scatter::Scatter()
    : EffectModule ("scatter", "Splinter", Fables::scatter)  // « Scatter » existe déjà (SoundGhost) : libellé Splinter, id gardé
{
    // Caractères (dans l'Advanced : l'écran principal garde ses 4 éléments, brief v14 §4) ; la graine n'est jamais
    // touchée par un mode.
    auto mode = [] (float division, float rest, float repeat, float chaos, float chaosAmount)
    {
        return std::vector<std::pair<juce::String, float>> {
            { "division", division }, { "triplet", 0.0f }, { "rest", rest }, { "repeat", repeat },
            { "chaos", chaos }, { "chaos_amount", chaosAmount }, { "mix", 100.0f } };
    };

    declareModes ({
        { "Shuffle", mode (2.0f, 10.0f, 25.0f, 0.0f, 35.0f) },  // doubles croches mélangées
        { "Stutter", mode (3.0f, 5.0f, 55.0f, 0.0f, 35.0f) },   // triples croches qui se répètent
        { "Sparse",  mode (1.0f, 35.0f, 10.0f, 0.0f, 35.0f) },  // croches, beaucoup de silences
        { "Broken",  mode (2.0f, 10.0f, 25.0f, 1.0f, 50.0f) },  // CHAOS : tape stops, reverses, stutters
    });
    declareModesInAdvanced();

    // Amount : la part des pas touchés (0 % = son d'origine, 100 % = tous les pas).
    declareMacro ("Amount");
    declareMainChoice ("division", 1, { 0, 1, 2, 3 });
    declareMainButton ("seed", "RANDOMIZE", "New random pattern (same pattern every time you play it)", MainButtonKind::randomize);
    declareMainButton ("chaos", "CHAOS", "Adds glitches to some steps: tape stop, reverse, stutter, half speed, pitch up, gate",
                       MainButtonKind::toggle);
    declareCategory (ModuleCategory::creative, false);

    declareGroup ("Timing", { "mode", "length", "division", "swing", "redraw" });
    declareGroup ("Pattern", { "seed", "rest", "repeat" });
    declareGroup ("Chaos", { "chaos", "chaos_amount", "chaos_tapestop", "chaos_reverse", "chaos_stutter", "chaos_tapelength" });
    declareGroup ("Chaos types", { "chaos_half", "chaos_up", "chaos_gate" });
    declareGroup ("Sound", { "fade", "output", "mix" });
}

void Scatter::addModuleParameters (juce::AudioProcessorParameterGroup& group)
{
    addChoice (group, "division", "Step", divisionNames(), 2);
    addSwitch (group, "triplet", "Triplet", false);
    attachToggleToLastControl ("triplet", "T", "Triplet: steps last 2/3 of the division (1/16 + T = 1/16T)");
    addChoice (group, "length", "Length", { "1 Bar", "2 Bars" }, 0);
    addKnob (group, "swing", "Swing", juce::NormalisableRange<float> (0.0f, 50.0f, 0.1f), 0.0f, percentText);
    addChoice (group, "redraw", "Each bar", { "Off", "On" }, 0);  // nouveau motif à chaque mesure
    addKnob (group, "seed", "Seed", juce::NormalisableRange<float> (1.0f, 9999.0f, 1.0f), 1.0f,
             [] (float v) { return juce::String (juce::roundToInt (v)); });
    addKnob (group, "rest", "Rests", juce::NormalisableRange<float> (0.0f, 40.0f, 0.1f), 10.0f, percentText);
    addKnob (group, "repeat", "Repeats", juce::NormalisableRange<float> (0.0f, 60.0f, 0.1f), 25.0f, percentText);
    addChoice (group, "chaos", "Chaos", { "Off", "On" }, 0);
    addKnob (group, "chaos_amount", "Chaos amount", juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 35.0f, percentText);
    addChoice (group, "chaos_tapestop", "Tape stop", { "Off", "On" }, 1);
    addChoice (group, "chaos_reverse", "Reverse", { "Off", "On" }, 1);
    addChoice (group, "chaos_stutter", "Stutter", { "Off", "On" }, 1);
    addChoice (group, "chaos_half", "Half speed", { "Off", "On" }, 1);
    addChoice (group, "chaos_up", "Pitch up", { "Off", "On" }, 1);
    addChoice (group, "chaos_gate", "Gate", { "Off", "On" }, 1);
    addKnob (group, "chaos_tapelength", "Tape stop length", juce::NormalisableRange<float> (50.0f, 100.0f, 0.1f), 80.0f, percentText);
    addKnob (group, "fade", "Fade", juce::NormalisableRange<float> (2.0f, 8.0f, 0.1f), 4.0f,
             [] (float v) { return juce::String (v, 1) + " ms"; });
    addKnob (group, "output", "Output", juce::NormalisableRange<float> (-12.0f, 12.0f, 0.1f), 0.0f, ParamFormat::db);
}

void Scatter::attachModule (juce::AudioProcessorValueTreeState& apvts)
{
    auto raw = [&] (const char* suffix) { return apvts.getRawParameterValue (paramId (suffix)); };
    divisionParam = raw ("division");
    tripletParam = raw ("triplet");
    lengthParam = raw ("length");
    swingParam = raw ("swing");
    redrawParam = raw ("redraw");
    seedParam = raw ("seed");
    restParam = raw ("rest");
    repeatParam = raw ("repeat");
    chaosParam = raw ("chaos");
    chaosAmountParam = raw ("chaos_amount");
    tapeLengthParam = raw ("chaos_tapelength");
    fadeParam = raw ("fade");
    outputParam = raw ("output");

    for (size_t g = 1; g < glitchParams.size(); ++g)
        glitchParams[g] = raw (glitchSuffixes[g]);
}

void Scatter::prepareModule (const juce::dsp::ProcessSpec& spec)
{
    // Tampon : deux boucles de 2 mesures à 30 BPM, à la fréquence de travail (brief v14 §4).
    engine.prepare ((int) spec.numChannels, spec.sampleRate, 8.0, 30.0);
    outputGain.reset (spec.sampleRate, 0.05);
}

void Scatter::resetModule() noexcept
{
    engine.reset();
    outputGain.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (outputParam->load()));
}

double Scatter::getTailSeconds() const noexcept
{
    // Une tranche de la boucle précédente peut encore ressortir pendant une boucle.
    return lengthParam != nullptr ? currentSettings().loopBeats * 60.0 / engine.getBpm() : 2.0;
}

SliceEngine::Settings Scatter::currentSettings() const noexcept
{
    SliceEngine::Settings s;
    const auto bars = lengthParam->load() >= 0.5f ? 2.0 : 1.0;
    s.loopBeats = bars * 4.0 * (double) juce::jlimit (1, 16, timeSigNumerator) / (double) juce::jlimit (1, 32, timeSigDenominator);
    s.loopBeats = juce::jmin (s.loopBeats, 8.0);  // le tampon tient deux boucles de 8 noires à 30 BPM

    auto step = divisionBeats[(size_t) juce::jlimit (0, (int) divisionBeats.size() - 1, (int) divisionParam->load())];

    if (tripletParam->load() >= 0.5f)
        step *= 2.0 / 3.0;

    s.steps = juce::jlimit (1, SliceEngine::maxSteps, juce::roundToInt (s.loopBeats / step));
    s.swing = swingParam->load() * 0.01;
    s.fadeMs = fadeParam->load();
    s.tapeStopLength = tapeLengthParam->load() * 0.01f;
    return s;
}

Scatter::Pattern Scatter::currentPattern (int steps) const noexcept
{
    Pattern p;
    p.seed = (juce::uint32) juce::roundToInt (seedParam->load());
    p.amount = juce::jlimit (0.0f, 1.0f, getMacro());
    p.rest = restParam->load() * 0.01f;
    p.repeat = repeatParam->load() * 0.01f;
    p.redrawEachLoop = redrawParam->load() >= 0.5f;
    p.chaos = chaosParam->load() >= 0.5f;
    p.chaosAmount = chaosAmountParam->load() * 0.01f;
    p.steps = steps;

    for (size_t g = 1; g < glitchParams.size(); ++g)
        p.enabled[g] = glitchParams[g]->load() >= 0.5f;

    return p;
}

// Un pas : touché si son tirage est sous Amount (Amount 0 = aucun, 100 % = tous). Touché : silence (Rests), répétition
// du pas d'avant (Repeats) ou une autre tranche de la boucle. Avec CHAOS, une part des pas touchés (Chaos Amount)
// reçoit une transformation parmi les types autorisés. Tout vient de (graine, pas, boucle si « nouveau motif à chaque
// mesure ») : aucun état, donc le même motif à chaque lecture.
SliceEngine::Step Scatter::decide (const Pattern& p, int step, juce::int64 loop) noexcept
{
    using Step = SliceEngine::Step;
    const auto key = p.redrawEachLoop ? loop : 0;
    auto r = [&] (int draw) { return random01 (p.seed, key, step, draw); };

    Step s;
    s.source = step;

    if (r (0) >= (double) p.amount || p.steps < 2)
        return s;

    const auto what = r (1);

    if (what < (double) p.rest)
    {
        s.kind = SliceEngine::Kind::rest;
        return s;
    }

    if (what < (double) (p.rest + p.repeat))
    {
        s.kind = SliceEngine::Kind::repeat;
        s.source = step > 0 ? step - 1 : p.steps - 1;
    }
    else
    {
        // Une autre tranche, jamais la même place.
        s.kind = SliceEngine::Kind::moved;
        s.source = (step + 1 + (int) (r (2) * (p.steps - 1))) % p.steps;
    }

    if (p.chaos && r (3) < (double) p.chaosAmount)
    {
        int allowed[(size_t) SliceEngine::Glitch::numGlitches] {};
        int count = 0;

        for (int g = 1; g < (int) SliceEngine::Glitch::numGlitches; ++g)
            if (p.enabled[(size_t) g])
                allowed[count++] = g;

        if (count > 0)
        {
            s.glitch = (SliceEngine::Glitch) allowed[juce::jlimit (0, count - 1, (int) (r (4) * count))];
            s.subdivisions = 2 + (int) (r (5) * 3.0);  // stutter : 2, 3 ou 4 sous-pas
        }
    }

    return s;
}

void Scatter::processWet (juce::dsp::AudioBlock<float> block) noexcept
{
    const auto settings = currentSettings();
    const auto pattern = currentPattern (settings.steps);
    stepCount.store (settings.steps, std::memory_order_relaxed);

    engine.process (block, settings, [&pattern] (int step, juce::int64 loop) { return decide (pattern, step, loop); });

    outputGain.setTargetValue (juce::Decibels::decibelsToGain (outputParam->load()));

    if (outputGain.isSmoothing() || std::abs (outputGain.getTargetValue() - 1.0f) > 1.0e-6f)
    {
        for (size_t i = 0; i < block.getNumSamples(); ++i)
        {
            const auto g = outputGain.getNextValue();

            for (size_t c = 0; c < block.getNumChannels(); ++c)
                block.getChannelPointer (c)[i] *= g;
        }
    }
}
