#include "Bitcrusher.h"
#include "../../ui/fables/FablesTheme.h"

#include "../ParamFormat.h"

namespace
{
    constexpr float minRateHz = 500.0f, maxRateHz = 48000.0f;
}

float Bitcrusher::quantize (float x, float bits) noexcept
{
    if (bits >= 16.0f)
        return x;

    // Pas q : 2 / 2^bits (pleine échelle -1..1). Arrondi au plus proche : 0 reste 0.
    const auto step = 2.0f / std::exp2 (juce::jlimit (1.0f, 16.0f, bits));
    return step * std::round (x / step);
}

Bitcrusher::Bitcrusher()
    : EffectModule ("bitcrusher", "Bitcrusher", Fables::bitcrusher)
{
    auto mode = [] (float bitsValue, float rate, float jitterPercent, float drivePercent, float toneHzValue, float mix)
    {
        return std::vector<std::pair<juce::String, float>> {
            { "bits", bitsValue }, { "rate", rate }, { "jitter", jitterPercent }, { "drive", drivePercent }, { "tone", toneHzValue },
            { "mix", mix } };
    };

    declareModes ({
        { "Sampler", mode (12.0f, 26000.0f, 0.0f, 10.0f, 12000.0f, 100.0f) },  // échantillonneur 12 bits des années 80
        { "8-Bit",   mode (8.0f, 22050.0f, 0.0f, 20.0f, 16000.0f, 100.0f) },
        { "Console", mode (5.0f, 11025.0f, 0.0f, 30.0f, 20000.0f, 100.0f) },   // marches et raies franches
        { "Lo-Res",  mode (3.0f, 6000.0f, 15.0f, 40.0f, 8000.0f, 70.0f) },
        { "Broken",  mode (2.0f, 2500.0f, 60.0f, 60.0f, 6000.0f, 60.0f) },     // cadence instable, presque du bruit
    });

    // Crush : moins de bits et une cadence plus basse (à gauche : presque propre).
    declareMacro ("Crush");
    declareCategory (ModuleCategory::color, false);

    declareGroup ("Digital", { "bits", "rate", "jitter" });
    declareGroup ("Color", { "drive", "tone", "mix" });
}

void Bitcrusher::addModuleParameters (juce::AudioProcessorParameterGroup& group)
{
    addKnob (group, "bits", "Bits", juce::NormalisableRange<float> (1.0f, 16.0f, 0.01f), 8.0f,
             [] (float v) { return juce::String (v, 1) + " bits"; });
    addKnob (group, "rate", "Rate", ParamFormat::skewed (minRateHz, maxRateHz, 8000.0f), 22050.0f, ParamFormat::hz);
    addKnob (group, "jitter", "Jitter", 0.0f);
    addKnob (group, "drive", "Drive", 20.0f);
    addKnob (group, "tone", "Tone", ParamFormat::skewed (1000.0f, 20000.0f, 6000.0f), 16000.0f, ParamFormat::hz);
}

void Bitcrusher::attachModule (juce::AudioProcessorValueTreeState& apvts)
{
    auto raw = [&] (const char* suffix) { return apvts.getRawParameterValue (paramId (suffix)); };
    bitsParam = raw ("bits");
    rateParam = raw ("rate");
    jitterParam = raw ("jitter");
    driveParam = raw ("drive");
    toneParam = raw ("tone");
}

void Bitcrusher::prepareModule (const juce::dsp::ProcessSpec& spec)
{
    sampleRate = spec.sampleRate;

    for (auto* s : { &bits, &jitter, &drive })
        s->reset (sampleRate, 0.05);

    rateHz.reset (sampleRate, 0.05);
    toneHz.reset (sampleRate, 0.05);
}

void Bitcrusher::resetModule() noexcept
{
    bits.setCurrentAndTargetValue (bitsTarget());
    jitter.setCurrentAndTargetValue (jitterParam->load() * 0.01f);
    drive.setCurrentAndTargetValue (driveParam->load() * 0.01f);
    rateHz.setCurrentAndTargetValue (rateTarget());
    toneHz.setCurrentAndTargetValue (toneParam->load());
    toneCoeffs = Svf::coeffs (toneHz.getCurrentValue(), sampleRate);
    held = {};
    holdCounter = nextHold = 1.0;

    for (auto& f : tone)
        f.reset();
}

float Bitcrusher::bitsTarget() const noexcept
{
    // Macro Crush (0,5 = neutre) : de +6 bits (plus propre) à -6 bits.
    return juce::jlimit (1.0f, 16.0f, bitsParam->load() - 12.0f * (getMacro() - 0.5f));
}

float Bitcrusher::rateTarget() const noexcept
{
    // ... et la cadence de x 4 à / 4 (deux octaves de chaque côté).
    return juce::jlimit (minRateHz, maxRateHz, rateParam->load() * std::exp2 (-4.0f * (getMacro() - 0.5f)));
}

void Bitcrusher::processWet (juce::dsp::AudioBlock<float> block) noexcept
{
    const auto numChannels = juce::jmin ((int) block.getNumChannels(), 2);
    const auto numSamples = (int) block.getNumSamples();

    bits.setTargetValue (bitsTarget());
    jitter.setTargetValue (jitterParam->load() * 0.01f);
    drive.setTargetValue (driveParam->load() * 0.01f);
    rateHz.setTargetValue (rateTarget());
    toneHz.setTargetValue (toneParam->load());

    for (int i = 0; i < numSamples; ++i)
    {
        if (toneHz.isSmoothing() && i % controlInterval == 0)
            toneCoeffs = Svf::coeffs (toneHz.skip (juce::jmin (controlInterval, numSamples - i)), sampleRate);

        const auto b = bits.getNextValue();
        const auto j = jitter.getNextValue();
        const auto gain = 1.0f + 3.0f * drive.getNextValue();  // jusqu'à x 4 dans la quantification, puis rendu
        const auto period = juce::jmax (1.0, sampleRate / (double) rateHz.getNextValue());

        // Nouvel échantillon tenu quand le compteur atteint la période (avec Jitter : période tirée au hasard ± 50 %).
        holdCounter += 1.0;

        if (holdCounter >= nextHold)
        {
            holdCounter -= nextHold;
            nextHold = period * (1.0 + (double) j * (random.nextDouble() - 0.5));

            for (int c = 0; c < numChannels; ++c)
                held[(size_t) c] = quantize (block.getChannelPointer ((size_t) c)[i] * gain, b) / gain;
        }

        // Tone à fond (20 kHz) : pas de filtre, les marches restent nettes.
        const auto filtered = toneHz.getCurrentValue() < 19900.0f;

        for (int c = 0; c < numChannels; ++c)
        {
            const auto y = tone[(size_t) c].lowPass (held[(size_t) c], toneCoeffs);
            block.getChannelPointer ((size_t) c)[i] = filtered ? y : held[(size_t) c];
        }
    }
}
