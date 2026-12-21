#include "Pumper.h"
#include "../../ui/fables/FablesTheme.h"

#include "../ParamFormat.h"

#include <array>

namespace
{
    constexpr double fallbackBpm = 120.0;      // sans hôte (standalone)
    constexpr double gainSmoothSeconds = 0.0015;  // lissage du gain : anti-clic
    constexpr float maxTension = 8.0f;

    // Divisions en noires : 1/16, 1/8, 1/4, 1/2, puis 1 mesure (-1).
    constexpr std::array<double, 5> beats { 0.25, 0.5, 1.0, 2.0, -1.0 };

    enum Shape { exponential, sine, square };
}

const juce::StringArray& Pumper::divisionNames()
{
    static const juce::StringArray names { "1/16", "1/8", "1/4", "1/2", "1 Bar" };
    return names;
}

const juce::StringArray& Pumper::shapeNames()
{
    static const juce::StringArray names { "Exponential", "Sine", "Square" };
    return names;
}

float Pumper::curve (int shape, float tension, float x) noexcept
{
    x = juce::jlimit (0.0f, 1.0f, x);

    switch (shape)
    {
        case sine:
            return 0.5f - 0.5f * std::cos (juce::MathConstants<float>::pi * x);

        case square:
            return x < 1.0f ? 0.0f : 1.0f;  // reste en bas jusqu'à la fin de Release, puis remonte d'un coup (lissé)

        case exponential:
        default:
        {
            // Tension > 0 : remonte d'abord lentement puis vite (le « pompage » classique) ; < 0 : l'inverse ; 0 : droite.
            const auto k = tension * maxTension;

            if (std::abs (k) < 1.0e-3f)
                return x;

            return (std::exp (k * x) - 1.0f) / (std::exp (k) - 1.0f);
        }
    }
}

Pumper::Pumper()
    : EffectModule ("pumper", "Pumper", Fables::pumper)
{
    auto mode = [] (float depthPercent, float releasePercent, float shape, float tensionPercent)
    {
        return std::vector<std::pair<juce::String, float>> {
            { "depth", depthPercent }, { "release", releasePercent }, { "shape", shape }, { "tension", tensionPercent },
            { "mix", 100.0f } };
    };

    // Courbes nommées : les mots DYNAMICS du moodboard (Punch, Glue) deviennent des courbes (décision v9 §16.1).
    // Les modes ne touchent ni à la division ni au décalage : on change de courbe sans perdre le calage.
    declareModes ({
        { "Classic", mode (80.0f, 70.0f, (float) exponential, 45.0f) },
        { "Smooth",  mode (60.0f, 100.0f, (float) sine, 0.0f) },
        { "Punch",   mode (95.0f, 35.0f, (float) exponential, 60.0f) },
        { "Glue",    mode (35.0f, 90.0f, (float) exponential, 20.0f) },
        { "Choppy",  mode (100.0f, 45.0f, (float) square, 0.0f) },
    });

    // Pump : la profondeur (tout à gauche = rien, au milieu = le réglage, tout à droite = deux fois plus).
    declareMacro ("Pump");
    declareMainChoice ("division", 1, { 0, 1, 2, 3, 4 });
    declareCategory (ModuleCategory::modulation, false);

    declareGroup ("Rhythm", { "division", "offset" });
    declareGroup ("Curve", { "depth", "release", "shape", "tension", "mix" });
}

void Pumper::addModuleParameters (juce::AudioProcessorParameterGroup& group)
{
    addChoice (group, "division", "Rate", divisionNames(), 2);
    addKnob (group, "depth", "Depth", 80.0f);
    addKnob (group, "release", "Release", juce::NormalisableRange<float> (5.0f, 100.0f, 0.1f), 70.0f,
             [] (float v) { return juce::String (juce::roundToInt (v)) + "%"; });
    addChoice (group, "shape", "Shape", shapeNames(), exponential);
    addKnob (group, "tension", "Tension", juce::NormalisableRange<float> (-100.0f, 100.0f, 0.1f), 45.0f, ParamFormat::signedPercent);
    addKnob (group, "offset", "Offset", juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 0.0f,
             [] (float v) { return juce::String (juce::roundToInt (v)) + "%"; });
}

void Pumper::attachModule (juce::AudioProcessorValueTreeState& apvts)
{
    auto raw = [&] (const char* suffix) { return apvts.getRawParameterValue (paramId (suffix)); };
    divisionParam = raw ("division");
    depthParam = raw ("depth");
    releaseParam = raw ("release");
    shapeParam = raw ("shape");
    tensionParam = raw ("tension");
    offsetParam = raw ("offset");
}

void Pumper::prepareModule (const juce::dsp::ProcessSpec& spec)
{
    sampleRate = spec.sampleRate;

    for (auto* s : { &depth, &release, &tension, &offset })
        s->reset (sampleRate, 0.05);

    gainCoeff = (float) (1.0 - std::exp (-1.0 / (gainSmoothSeconds * sampleRate)));
}

void Pumper::resetModule() noexcept
{
    depth.setCurrentAndTargetValue (depthTarget());
    release.setCurrentAndTargetValue (releaseParam->load() * 0.01f);
    tension.setCurrentAndTargetValue (tensionParam->load() * 0.01f);
    offset.setCurrentAndTargetValue (offsetParam->load() * 0.01f);
    beatPosition = transport.hasPosition ? transport.ppq : 0.0;
    gain = 1.0f;
}

double Pumper::divisionBeats() const noexcept
{
    const auto index = juce::jlimit (0, (int) beats.size() - 1, (int) divisionParam->load());
    const auto b = beats[(size_t) index];

    if (b > 0.0)
        return b;

    // Une mesure : numérateur x (4 / dénominateur) noires.
    return juce::jlimit (1, 32, transport.timeSigNumerator) * 4.0 / juce::jlimit (1, 32, transport.timeSigDenominator);
}

float Pumper::depthTarget() const noexcept
{
    return juce::jlimit (0.0f, 1.0f, depthParam->load() * 0.01f * 2.0f * getMacro());
}

void Pumper::processWet (juce::dsp::AudioBlock<float> block) noexcept
{
    const auto numChannels = (int) block.getNumChannels();
    const auto numSamples = (int) block.getNumSamples();

    depth.setTargetValue (depthTarget());
    release.setTargetValue (releaseParam->load() * 0.01f);
    tension.setTargetValue (tensionParam->load() * 0.01f);
    offset.setTargetValue (offsetParam->load() * 0.01f);

    // Horloge : celle de l'hôte quand il joue (position exacte), sinon la nôtre, au dernier tempo connu.
    if (transport.bpm > 1.0)
        lastBpm = juce::jlimit (20.0, 400.0, transport.bpm);

    if (transport.isPlaying && transport.hasPosition)
        beatPosition = transport.ppq;

    const auto beatsPerSample = lastBpm / 60.0 / sampleRate;
    const auto division = divisionBeats();
    const auto shape = juce::jlimit (0, (int) square, (int) shapeParam->load());

    for (int i = 0; i < numSamples; ++i)
    {
        const auto d = depth.getNextValue();
        const auto r = juce::jmax (0.01f, release.getNextValue());
        const auto t = tension.getNextValue();
        const auto o = offset.getNextValue();

        // Position dans la division (0 au temps, plus Offset), puis courbe de remontée.
        // Courbe recalculée tous les 16 échantillons (Q3) ; le lissage de 1,5 ms gomme les marches. Le creux du temps
        // n'attend pas : dès que la phase repart de zéro, on recalcule.
        auto phase = std::fmod (beatPosition / division + (double) o, 1.0);
        phase = phase < 0.0 ? phase + 1.0 : phase;

        if (i % 16 == 0 || phase < lastPhase)
        {
            const auto x = (float) phase / r;
            target = 1.0f - d * (1.0f - (x >= 1.0f ? 1.0f : curve (shape, t, x)));
        }

        lastPhase = phase;

        gain += gainCoeff * (target - gain);
        beatPosition += beatsPerSample;

        for (int c = 0; c < numChannels; ++c)
            block.getChannelPointer ((size_t) c)[i] *= gain;
    }
}
