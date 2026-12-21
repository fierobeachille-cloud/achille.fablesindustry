#include "Reverse.h"
#include "../../ui/fables/FablesTheme.h"

#include "../ParamFormat.h"

#include <array>

namespace
{
    constexpr double fallbackBpm = 120.0;
    constexpr double fadeOutSeconds = 0.006;          // descente en fin de segment : la jointure ne claque jamais
    constexpr double maxCaptureSeconds = 2.0 * 8.0 + 0.5;  // 2 segments de 2 mesures à 60 BPM

    // Divisions en noires : 1/16, 1/8, 1/4, 1/2, puis 1 et 2 mesures (négatif = mesures).
    constexpr std::array<double, 6> beats { 0.25, 0.5, 1.0, 2.0, -1.0, -2.0 };
}

const juce::StringArray& Reverse::divisionNames()
{
    static const juce::StringArray names { "1/16", "1/8", "1/4", "1/2", "1 Bar", "2 Bars" };
    return names;
}

Reverse::Reverse()
    : EffectModule ("reverse", "Reverse", Fables::reverse)
{
    auto mode = [] (float division, float triplet, float fadePercent, float mix)
    {
        return std::vector<std::pair<juce::String, float>> {
            { "division", division }, { "triplet", triplet }, { "fade", fadePercent }, { "mix", mix } };
    };

    declareModes ({
        { "Classic", mode (2.0f, 0.0f, 4.0f, 100.0f) },   // une noire à l'envers
        { "Swell",   mode (3.0f, 0.0f, 60.0f, 100.0f) },  // demi-mesure qui monte lentement
        { "Long",    mode (4.0f, 0.0f, 12.0f, 100.0f) },  // une mesure entière
        { "Stutter", mode (0.0f, 0.0f, 8.0f, 100.0f) },   // doubles croches
        { "Triplet", mode (1.0f, 1.0f, 6.0f, 100.0f) },   // croches de triolet
    });

    // Swell : la montée de chaque segment (à gauche coupé net, à droite très progressif).
    declareMacro ("Swell");
    declareMainChoice ("division", 1, { 0, 1, 2, 3, 4, 5 });
    declareCategory (ModuleCategory::creative, false);

    declareGroup ("Segments", { "division", "fade", "mix" });
}

void Reverse::addModuleParameters (juce::AudioProcessorParameterGroup& group)
{
    addChoice (group, "division", "Length", divisionNames(), 2);
    addSwitch (group, "triplet", "Triplet", false);
    attachToggleToLastControl ("triplet", "T", "Triplet: segments last 2/3 of the division (1/8 + T = 1/8T)");
    addKnob (group, "fade", "Fade", juce::NormalisableRange<float> (1.0f, 60.0f, 0.1f), 4.0f,
             [] (float v) { return juce::String (juce::roundToInt (v)) + "%"; });
}

void Reverse::attachModule (juce::AudioProcessorValueTreeState& apvts)
{
    auto raw = [&] (const char* suffix) { return apvts.getRawParameterValue (paramId (suffix)); };
    divisionParam = raw ("division");
    tripletParam = raw ("triplet");
    fadeParam = raw ("fade");
}

void Reverse::prepareModule (const juce::dsp::ProcessSpec& spec)
{
    sampleRate = spec.sampleRate;
    fade.reset (sampleRate, 0.05);
    capture.prepare ((int) spec.numChannels, (int) std::ceil (maxCaptureSeconds * sampleRate));
}

void Reverse::resetModule() noexcept
{
    lastSegmentBeats = segmentBeats();
    switchGain = 1.0f;
    fade.setCurrentAndTargetValue (fadeTarget());
    capture.reset();
    beatPosition = transport.hasPosition ? transport.ppq : 0.0;
    lastSegmentBeats = segmentBeats();
    outGain = 0.0f;
    capturedSamples = 0.0;
    previousU = 0.0;
    segmentReady = false;
}

double Reverse::getTailSeconds() const noexcept
{
    // Le dernier segment joué peut encore ressortir à l'envers pendant deux segments.
    return divisionParam != nullptr ? 2.0 * segmentBeats() * 60.0 / lastBpm : 1.0;
}

double Reverse::segmentBeats() const noexcept
{
    const auto index = juce::jlimit (0, (int) beats.size() - 1, (int) divisionParam->load());
    auto b = beats[(size_t) index];

    if (b < 0.0)
        b = -b * juce::jlimit (1, 32, transport.timeSigNumerator) * 4.0 / juce::jlimit (1, 32, transport.timeSigDenominator);

    if (tripletParam != nullptr && tripletParam->load() >= 0.5f)
        b *= 2.0 / 3.0;

    return b;
}

float Reverse::fadeTarget() const noexcept
{
    return juce::jlimit (0.01f, 0.6f, fadeParam->load() * 0.01f * 2.0f * getMacro());
}

void Reverse::processWet (juce::dsp::AudioBlock<float> block) noexcept
{
    const auto numChannels = juce::jmin ((int) block.getNumChannels(), capture.getNumChannels());
    const auto numSamples = (int) block.getNumSamples();

    fade.setTargetValue (fadeTarget());

    if (transport.bpm > 1.0)
        lastBpm = juce::jlimit (20.0, 400.0, transport.bpm);

    if (transport.isPlaying && transport.hasPosition)
        beatPosition = transport.ppq;

    // Segment : en noires, puis en échantillons (borné par le tampon : deux segments doivent y tenir).
    const auto wantedBeats = segmentBeats();
    auto segBeats = lastSegmentBeats;
    const auto beatsPerSample = lastBpm / 60.0 / sampleRate;
    const auto maxSegmentSamples = ((double) capture.capacity() - 8.0) / 2.0;
    auto segmentSamples = juce::jmin (segBeats / beatsPerSample, maxSegmentSamples);
    const auto switchStep = (float) (1.0 / (fadeOutSeconds * sampleRate));

    const auto fadeOutSamples = juce::jmax (1.0, fadeOutSeconds * sampleRate);

    for (int i = 0; i < numSamples; ++i)
    {
        for (int c = 0; c < numChannels; ++c)
            capture.write (c, block.getChannelPointer ((size_t) c)[i]);

        // Division changée : la position dans le segment saute. Le son descend en 6 ms, la nouvelle longueur prend effet au
        // silence, puis il remonte (avant la v0.11, le saut s'entendait : un clic à chaque changement de Length).
        const bool changing = std::abs (wantedBeats - segBeats) > 1.0e-9;
        switchGain = juce::jlimit (0.0f, 1.0f, switchGain + (changing ? -switchStep : switchStep));

        if (changing && switchGain <= 0.0f)
        {
            segBeats = lastSegmentBeats = wantedBeats;
            segmentSamples = juce::jmin (segBeats / beatsPerSample, maxSegmentSamples);
        }

        // Position dans le segment (échantillons) : 0 au début, segmentSamples à la fin.
        auto inSegment = std::fmod (beatPosition, segBeats);
        inSegment = inSegment < 0.0 ? inSegment + segBeats : inSegment;
        const auto u = juce::jmin (inSegment / beatsPerSample, segmentSamples - 1.0);
        const auto remaining = segmentSamples - u;

        // Nouveau segment : il se joue à l'envers seulement si le précédent a été capturé en entier.
        if (u < previousU)
            segmentReady = capturedSamples >= segmentSamples - 1.0;

        previousU = u;
        capturedSamples += 1.0;

        // Enveloppe : montée sur Fade x segment, descente sur 6 ms avant la fin.
        const auto f = (double) fade.getNextValue();
        const auto rise = juce::jlimit (0.0, 1.0, u / juce::jmax (1.0, f * segmentSamples));
        const auto fall = juce::jlimit (0.0, 1.0, remaining / fadeOutSamples);
        const auto shape = (float) juce::jmin (rise, fall);
        outGain = shape * shape * (3.0f - 2.0f * shape);  // courbe en S : pas d'angle

        // Le segment précédent, lu à l'envers : retard de 2u + 1 (interpolé si le tempo ne tombe pas juste).
        const auto delay = juce::jmax (CaptureBuffer::minimumHermiteDelay, 2.0 * u + 1.0);

        // Son tel quel (démarrage) : il ne plonge en fin de segment que si le suivant se jouera à l'envers.
        const auto nextReady = capturedSamples + remaining >= segmentSamples - 1.0;
        const auto dryGain = nextReady ? (float) fall : 1.0f;
        const auto switchCurve = switchGain * switchGain * (3.0f - 2.0f * switchGain);

        for (int c = 0; c < numChannels; ++c)
        {
            auto& sample = block.getChannelPointer ((size_t) c)[i];
            sample = switchCurve * (segmentReady ? outGain * capture.readHermite (c, delay) : sample * dryGain);
        }

        capture.advance();
        beatPosition += beatsPerSample;
    }
}
