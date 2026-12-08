#include "Flanger.h"
#include "../../ui/fables/FablesTheme.h"

#include "../DspUtils.h"
#include "../ParamFormat.h"

namespace
{
    constexpr float maxFeedback = 0.95f;     // sécurité interne : jamais 1, la résonance s'éteint toujours
    constexpr double minDelayMs = 0.1;       // plus court : la lecture interpolée lirait des échantillons pas encore écrits
    constexpr float dampingFixedHz = 14000.0f;  // passe-bas interne de la boucle (Damping n'est plus un réglage)
}

Flanger::Flanger()
    : EffectModule ("flanger", "Flanger", Fables::flanger)
{
    // Spec d'Anis §3 : Rate, Depth, Delay (ms), Feedback (%), Stereo (%), Mix.
    auto mode = [] (float rateHz, float depthPercent, float delayMs, float feedbackPercent, float stereoPercent, float mix)
    {
        return std::vector<std::pair<juce::String, float>> {
            { "rate", rateHz }, { "depth", depthPercent }, { "manual", delayMs }, { "feedback", feedbackPercent },
            { "stereo", stereoPercent }, { "mix", mix } };
    };

    declareModes ({
        { "Smooth",   mode (0.25f, 45.0f, 2.8f, 12.0f, 35.0f, 35.0f) },   // doux, fluide
        { "Vortex",   mode (0.15f, 80.0f, 1.2f, 55.0f, 65.0f, 50.0f) },   // réacteur, balayage profond (ex-Jet)
        { "Metallic", mode (0.60f, 65.0f, 0.9f, -50.0f, 45.0f, 45.0f) },  // résonant, creusé
    });

    declareMacro ("Amount");
    declareAmountModel();
    declareCategory (ModuleCategory::modulation, false);

    // Advanced : exactement les 7 contrôles de la spec.
    declareGroup ("Sweep", { "rate", "depth", "manual" });
    declareGroup ("Tone", { "feedback", "stereo", "mix", "output" });
    declareHiddenControls ({ "damping", "shape" });
}

void Flanger::addModuleParameters (juce::AudioProcessorParameterGroup& group)
{
    addKnob (group, "rate", "Rate", ParamFormat::skewed (0.05f, 5.0f, 0.5f), 0.25f, ParamFormat::hz);
    addKnob (group, "depth", "Depth", 45.0f);
    addKnob (group, "manual", "Delay", ParamFormat::skewed (0.25f, 6.0f, 1.5f), 2.8f, ParamFormat::ms);
    addKnob (group, "feedback", "Feedback", juce::NormalisableRange<float> (-70.0f, 70.0f, 0.1f), 12.0f, ParamFormat::signedPercent);
    addKnob (group, "stereo", "Stereo", 35.0f);

    // Anciens réglages : cachés, sans effet sur le son (compatibilité des projets).
    addKnob (group, "damping", "Damping", ParamFormat::skewed (1000.0f, 20000.0f, 6000.0f), 14000.0f, ParamFormat::hz);
    addChoice (group, "shape", "Shape", { "Sine", "Triangle" }, 0);
}

void Flanger::attachModule (juce::AudioProcessorValueTreeState& apvts)
{
    auto raw = [&] (const char* suffix) { return apvts.getRawParameterValue (paramId (suffix)); };
    rateParam = raw ("rate");
    depthParam = raw ("depth");
    manualParam = raw ("manual");
    feedbackParam = raw ("feedback");
    stereoParam = raw ("stereo");
    dampingParam = raw ("damping");
    shapeParam = raw ("shape");
}

void Flanger::prepareModule (const juce::dsp::ProcessSpec& spec)
{
    sampleRate = spec.sampleRate;

    for (auto* s : { &rate, &depth, &feedback, &stereo })
        s->reset (sampleRate, 0.05);

    feedback.reset (sampleRate, 0.08);  // le passage du signe se fait en douceur
    manualMs.reset (sampleRate, 0.08);

    // Retard maximal : Manual + profondeur (jusqu'à 2 x Manual, borné) + marge d'interpolation.
    lineSize = juce::nextPowerOfTwo ((int) std::ceil (maxDelayMs * 2.0 * 0.001 * sampleRate) + 8);
    lineMask = lineSize - 1;
    line.assign ((size_t) (2 * lineSize), 0.0f);
}

void Flanger::resetModule() noexcept
{
    rate.setCurrentAndTargetValue (juce::jlimit (0.05f, 5.0f, rateParam->load()));
    depth.setCurrentAndTargetValue (depthTarget());
    feedback.setCurrentAndTargetValue (feedbackTarget());
    stereo.setCurrentAndTargetValue (stereoParam->load() * 0.005f);  // 100 % = LFO droit décalé d'une demi-période
    manualMs.setCurrentAndTargetValue (juce::jlimit (0.25f, 6.0f, manualParam->load()));
    dampingCoeffs = Svf::coeffs (dampingFixedHz, sampleRate);

    std::fill (line.begin(), line.end(), 0.0f);
    writePos = 0;
    lfoPhase = 0.0f;
    lastOut = {};

    for (auto& f : damping)
        f.reset();
}

float Flanger::feedbackTarget() const noexcept
{
    // Amount (spec §3) : Feedback x (0,75 + 0,25 a), polarité gardée ; ±70 % au plus, borne interne 0,95.
    const auto a = juce::jlimit (0.0f, 1.0f, getAmount());
    const auto f = juce::jlimit (-0.7f, 0.7f, feedbackParam->load() * 0.01f);
    return juce::jlimit (-maxFeedback, maxFeedback, f * (0.75f + 0.25f * a));
}

float Flanger::depthTarget() const noexcept
{
    // Amount (spec §3) : Depth x (0,5 + 0,5 a).
    const auto a = juce::jlimit (0.0f, 1.0f, getAmount());
    return juce::jlimit (0.0f, 1.0f, depthParam->load() * 0.01f * (0.5f + 0.5f * a));
}

// Lecture interpolée (Hermite 4 points) : balayage propre, sans grésillement.
float Flanger::readLine (int channel, float delaySamples) const noexcept
{
    const auto* data = line.data() + channel * lineSize;
    auto readPos = (float) writePos - delaySamples;

    if (readPos < 0.0f)
        readPos += (float) lineSize;

    const auto index = (int) readPos;
    const auto frac = readPos - (float) index;
    const auto x0 = data[(index - 1) & lineMask];
    const auto x1 = data[index & lineMask];
    const auto x2 = data[(index + 1) & lineMask];
    const auto x3 = data[(index + 2) & lineMask];
    const auto c1 = 0.5f * (x2 - x0);
    const auto c2 = x0 - 2.5f * x1 + 2.0f * x2 - 0.5f * x3;
    const auto c3 = 0.5f * (x3 - x0) + 1.5f * (x1 - x2);
    return ((c3 * frac + c2) * frac + c1) * frac + x1;
}

void Flanger::processWet (juce::dsp::AudioBlock<float> block) noexcept
{
    const auto numChannels = juce::jmin ((int) block.getNumChannels(), 2);
    const auto numSamples = (int) block.getNumSamples();

    rate.setTargetValue (juce::jlimit (0.05f, 5.0f, rateParam->load()));
    depth.setTargetValue (depthTarget());
    feedback.setTargetValue (feedbackTarget());
    stereo.setTargetValue (stereoParam->load() * 0.005f);
    manualMs.setTargetValue (juce::jlimit (0.25f, 6.0f, manualParam->load()));

    const auto minDelay = (float) (minDelayMs * 0.001 * sampleRate);
    const auto maxDelay = (float) (maxDelayMs * 0.001 * sampleRate);

    for (int i = 0; i < numSamples; ++i)
    {
        const auto r = rate.getNextValue();
        const auto d = depth.getNextValue();
        const auto fb = feedback.getNextValue();
        const auto spread = stereo.getNextValue();
        const auto centre = manualMs.getNextValue() * 0.001f * (float) sampleRate;

        // Compensation : plus la résonance est forte, plus les pics du peigne montent ; on en retire une partie.
        const auto outGain = 1.0f - 0.2f * std::abs (fb);

        for (int c = 0; c < numChannels; ++c)
        {
            // LFO 0..1 sinusoïdal (spec : forme fixe), décalé à droite selon Stereo (100 % = demi-période).
            auto phase = lfoPhase + (c == 1 ? spread : 0.0f);
            phase -= std::floor (phase);
            const auto lfo = 0.5f - 0.5f * DspUtils::fastSin2Pi (phase + 0.25f);

            // Le retard balaie de Manual / 8 à Manual x (1 + Depth) : plus Depth est grand, plus le balayage est long.
            const auto low = centre * (1.0f - 0.875f * d), high = centre * (1.0f + d);
            const auto delay = juce::jlimit (minDelay, maxDelay, low + (high - low) * lfo);

            const auto delayed = readLine (c, delay);
            auto& sample = block.getChannelPointer ((size_t) c)[i];
            const auto toLine = sample + fb * DspUtils::softClip (damping[(size_t) c].lowPass (delayed, dampingCoeffs));
            line[(size_t) (c * lineSize + writePos)] = toLine;
            sample = delayed * outGain;
        }

        DspUtils::advancePhase (lfoPhase, r / (float) sampleRate);
        writePos = (writePos + 1) & lineMask;
    }
}
