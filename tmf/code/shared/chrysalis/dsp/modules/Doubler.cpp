#include "Doubler.h"
#include "../../ui/fables/FablesTheme.h"

#include "../DspUtils.h"
#include "../ParamFormat.h"

namespace
{
    // Chaque voix : un écart de retard (x Time), une place dans l'image (-1 = gauche, +1 = droite), une dérive lente à
    // sa propre vitesse (Hz, nombres sans rapport simple : la somme ne se répète jamais).
    struct VoiceShape
    {
        float timeScale, pan, driftHz, driftShape;
    };

    constexpr std::array<VoiceShape, Doubler::maxVoices> voiceShapes { {
        { 1.00f, -1.0f, 0.23f, 0.35f },
        { 1.27f, 1.0f, 0.31f, 0.55f },
        { 0.71f, -0.45f, 0.37f, 0.20f },
        { 1.53f, 0.45f, 0.17f, 0.70f },
    } };

    // Dérive : deux sinus mêlés (pas un LFO pur, moins reconnaissable), -1..1.
    inline float drift (float phase, float shape) noexcept
    {
        return (1.0f - shape) * DspUtils::fastSin2Pi (phase) + shape * DspUtils::fastSin2Pi (2.71f * phase + 0.3f);
    }
}

Doubler::Doubler()
    : EffectModule ("doubler", "Doubler", Fables::doubler)
{
    auto mode = [] (float time, float cents, float widthPercent, float voices, float toneHzValue, float mix)
    {
        return std::vector<std::pair<juce::String, float>> {
            { "time", time }, { "detune", cents }, { "width", widthPercent }, { "voices", voices }, { "tone", toneHzValue },
            { "mix", mix } };
    };

    declareModes ({
        { "Natural", mode (18.0f, 6.0f, 70.0f, 0.0f, 12000.0f, 45.0f) },
        { "Tight",   mode (9.0f, 3.0f, 55.0f, 0.0f, 16000.0f, 40.0f) },
        { "Wide",    mode (24.0f, 8.0f, 100.0f, 0.0f, 12000.0f, 50.0f) },
        { "Thick",   mode (20.0f, 10.0f, 85.0f, 1.0f, 10000.0f, 50.0f) },
        { "Vintage", mode (28.0f, 12.0f, 75.0f, 1.0f, 6000.0f, 45.0f) },
    });

    // Thick : plus de désaccord et plus large (à gauche : doublage serré au centre).
    declareMacro ("Thick");
    declareCategory (ModuleCategory::modulation, false);

    declareGroup ("Takes", { "voices", "time", "detune" });
    declareGroup ("Image", { "width", "tone", "mix" });
}

void Doubler::addModuleParameters (juce::AudioProcessorParameterGroup& group)
{
    addKnob (group, "time", "Time", ParamFormat::skewed (5.0f, (float) maxTimeMs, 18.0f), 18.0f, ParamFormat::ms);
    addKnob (group, "detune", "Detune", juce::NormalisableRange<float> (0.0f, 25.0f, 0.1f), 6.0f,
             [] (float v) { return juce::String (v, 1) + " ct"; });
    addKnob (group, "width", "Width", 70.0f);
    addChoice (group, "voices", "Takes", { "2 takes", "4 takes" }, 0);
    addKnob (group, "tone", "Tone", ParamFormat::skewed (2000.0f, 20000.0f, 8000.0f), 12000.0f, ParamFormat::hz);
}

void Doubler::attachModule (juce::AudioProcessorValueTreeState& apvts)
{
    auto raw = [&] (const char* suffix) { return apvts.getRawParameterValue (paramId (suffix)); };
    timeParam = raw ("time");
    detuneParam = raw ("detune");
    widthParam = raw ("width");
    voicesParam = raw ("voices");
    toneParam = raw ("tone");
}

void Doubler::prepareModule (const juce::dsp::ProcessSpec& spec)
{
    sampleRate = spec.sampleRate;

    for (auto* s : { &timeMs, &detune, &width })
        s->reset (sampleRate, 0.1);

    voiceCount.reset (sampleRate, 0.05);
    toneHz.reset (sampleRate, 0.05);

    // Retard max : la voix la plus lointaine (x 1,53) à Time max, plus la dérive, sa marge et l'interpolation.
    lineSize = juce::nextPowerOfTwo ((int) std::ceil ((maxTimeMs * 1.53 + 2.0 * maxDriftMs) * 0.001 * sampleRate) + 8);
    lineMask = lineSize - 1;
    line.assign ((size_t) lineSize, 0.0f);
}

void Doubler::resetModule() noexcept
{
    timeMs.setCurrentAndTargetValue (timeParam->load());
    detune.setCurrentAndTargetValue (detuneTarget());
    width.setCurrentAndTargetValue (widthTarget());
    voiceCount.setCurrentAndTargetValue (voicesParam->load() >= 0.5f ? 1.0f : 0.0f);
    toneHz.setCurrentAndTargetValue (toneParam->load());
    toneCoeffs = Svf::coeffs (toneHz.getCurrentValue(), sampleRate);
    std::fill (line.begin(), line.end(), 0.0f);
    writePos = 0;

    for (size_t v = 0; v < driftPhase.size(); ++v)
        driftPhase[v] = 0.25f * (float) v;

    for (auto& f : tone)
        f.reset();
}

float Doubler::detuneTarget() const noexcept
{
    return juce::jlimit (0.0f, 25.0f, detuneParam->load() * 2.0f * getMacro());
}

float Doubler::widthTarget() const noexcept
{
    return juce::jlimit (0.0f, 1.0f, widthParam->load() * 0.01f + 0.8f * (getMacro() - 0.5f));
}

float Doubler::readLine (float delaySamples) const noexcept
{
    auto readPos = (float) writePos - delaySamples;

    if (readPos < 0.0f)
        readPos += (float) lineSize;

    const auto index = (int) readPos;
    const auto frac = readPos - (float) index;
    const auto x0 = line[(size_t) ((index - 1) & lineMask)];
    const auto x1 = line[(size_t) (index & lineMask)];
    const auto x2 = line[(size_t) ((index + 1) & lineMask)];
    const auto x3 = line[(size_t) ((index + 2) & lineMask)];
    const auto c1 = 0.5f * (x2 - x0);
    const auto c2 = x0 - 2.5f * x1 + 2.0f * x2 - 0.5f * x3;
    const auto c3 = 0.5f * (x3 - x0) + 1.5f * (x1 - x2);
    return ((c3 * frac + c2) * frac + c1) * frac + x1;
}

void Doubler::processWet (juce::dsp::AudioBlock<float> block) noexcept
{
    const auto numChannels = juce::jmin ((int) block.getNumChannels(), 2);
    const auto numSamples = (int) block.getNumSamples();

    timeMs.setTargetValue (timeParam->load());
    detune.setTargetValue (detuneTarget());
    width.setTargetValue (widthTarget());
    voiceCount.setTargetValue (voicesParam->load() >= 0.5f ? 1.0f : 0.0f);
    toneHz.setTargetValue (toneParam->load());

    auto* left = block.getChannelPointer (0);
    auto* right = block.getChannelPointer ((size_t) (numChannels - 1));
    const auto msToSamples = 0.001f * (float) sampleRate;

    for (int i = 0; i < numSamples; ++i)
    {
        if (toneHz.isSmoothing() && i % controlInterval == 0)
            toneCoeffs = Svf::coeffs (toneHz.skip (juce::jmin (controlInterval, numSamples - i)), sampleRate);

        const auto t = timeMs.getNextValue();
        const auto cents = detune.getNextValue();
        const auto w = width.getNextValue();

        // Taux de contrôle (32 échantillons) : amplitude de dérive et gains de panoramique, qui bougent lentement.
        if (i % controlInterval == 0)
        {
            for (int v = 0; v < maxVoices; ++v)
            {
                const auto& shape = voiceShapes[(size_t) v];

                // Amplitude de la dérive (en échantillons) pour un écart de hauteur de « cents » : 2^(c/1200) - 1 = 2 pi f A.
                const auto amplitude = (std::exp2 (cents / 1200.0f) - 1.0f) / (juce::MathConstants<float>::twoPi * shape.driftHz);
                driftSamples[(size_t) v] = juce::jmin ((float) maxDriftMs * msToSamples, amplitude * (float) sampleRate);

                // Panoramique à puissance constante, écartement réglé par Width.
                const auto pan = 0.5f + 0.5f * shape.pan * w;
                panLeft[(size_t) v] = std::sqrt (1.0f - pan);
                panRight[(size_t) v] = std::sqrt (pan);
            }
        }
        const auto extra = voiceCount.getNextValue();  // 0 : 2 prises, 1 : 4 prises (fondu entre les deux)

        line[(size_t) writePos] = numChannels == 2 ? 0.5f * (left[i] + right[i]) : left[i];

        float outL = 0.0f, outR = 0.0f;

        for (int v = 0; v < maxVoices; ++v)
        {
            const auto gain = v < 2 ? 1.0f : extra;

            const auto& shape = voiceShapes[(size_t) v];
            auto& phase = driftPhase[(size_t) v];
            DspUtils::advancePhase (phase, shape.driftHz / (float) sampleRate);

            if (gain <= 0.0f)
                continue;

            const auto delay = (t * shape.timeScale) * msToSamples + driftSamples[(size_t) v] * drift (phase, shape.driftShape);
            const auto sample = gain * readLine (juce::jmax (4.0f, delay + (float) maxDriftMs * msToSamples));

            outL += sample * panLeft[(size_t) v];
            outR += sample * panRight[(size_t) v];
        }

        // Normalisation : 2 ou 4 prises gardent à peu près le niveau d'une seule.
        const auto norm = 1.0f / std::sqrt (2.0f + 2.0f * extra);
        outL = tone[0].lowPass (outL * norm * juce::MathConstants<float>::sqrt2, toneCoeffs);
        outR = tone[1].lowPass (outR * norm * juce::MathConstants<float>::sqrt2, toneCoeffs);

        if (numChannels == 2)
        {
            left[i] = outL;
            right[i] = outR;
        }
        else
        {
            left[i] = 0.5f * (outL + outR);
        }

        writePos = (writePos + 1) & lineMask;
    }
}
