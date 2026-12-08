#include "PitchShift.h"
#include "../../ui/fables/FablesTheme.h"

#include "../DspUtils.h"
#include "../ParamFormat.h"

namespace
{
    constexpr double maxWindowMs = 120.0;
}

PitchShift::PitchShift()
    : EffectModule ("pitch", "Pitch Shift", Fables::pitch)
{
    auto mode = [] (float semitones, float windowValue, float toneValue, float mix)
    {
        return std::vector<std::pair<juce::String, float>> {
            { "semitones", semitones }, { "fine", 0.0f }, { "window", windowValue }, { "tone", toneValue }, { "mix", mix } };
    };

    declareModes ({
        { "Octave Up",   mode (12.0f, 40.0f, 12000.0f, 45.0f) },
        { "Octave Down", mode (-12.0f, 70.0f, 16000.0f, 50.0f) },
        { "Fifth",       mode (7.0f, 50.0f, 14000.0f, 45.0f) },
        { "Fourth Down", mode (-5.0f, 50.0f, 16000.0f, 45.0f) },
        { "Sub",         mode (-24.0f, 90.0f, 6000.0f, 40.0f) },
    });

    // Spread : gauche et droite désaccordées en sens opposés (à gauche : mono, à droite : large).
    declareMacro ("Spread");
    declareCategory (ModuleCategory::creative, false);

    declareGroup ("Pitch", { "semitones", "fine", "window" });
    declareGroup ("Color", { "spread", "tone", "mix" });
}

void PitchShift::addModuleParameters (juce::AudioProcessorParameterGroup& group)
{
    addKnob (group, "semitones", "Semitones", juce::NormalisableRange<float> (-24.0f, 24.0f, 1.0f), 12.0f,
             [] (float v) { const auto n = juce::roundToInt (v); return (n > 0 ? "+" : "") + juce::String (n) + " st"; });
    addKnob (group, "fine", "Fine", juce::NormalisableRange<float> (-50.0f, 50.0f, 0.1f), 0.0f,
             [] (float v) { return juce::String (juce::roundToInt (v)) + " ct"; });
    addKnob (group, "window", "Window", ParamFormat::skewed (20.0f, (float) maxWindowMs, 50.0f), 50.0f, ParamFormat::ms);
    addKnob (group, "spread", "Spread", juce::NormalisableRange<float> (0.0f, 25.0f, 0.1f), 6.0f,
             [] (float v) { return juce::String (v, 1) + " ct"; });
    addKnob (group, "tone", "Tone", ParamFormat::skewed (2000.0f, 20000.0f, 8000.0f), 16000.0f, ParamFormat::hz);
}

void PitchShift::attachModule (juce::AudioProcessorValueTreeState& apvts)
{
    auto raw = [&] (const char* suffix) { return apvts.getRawParameterValue (paramId (suffix)); };
    semitonesParam = raw ("semitones");
    fineParam = raw ("fine");
    windowParam = raw ("window");
    spreadParam = raw ("spread");
    toneParam = raw ("tone");
}

void PitchShift::prepareModule (const juce::dsp::ProcessSpec& spec)
{
    sampleRate = spec.sampleRate;
    cents.reset (sampleRate, 0.05);
    windowMs.reset (sampleRate, 0.1);
    spread.reset (sampleRate, 0.1);
    toneHz.reset (sampleRate, 0.05);
    capture.prepare ((int) spec.numChannels, (int) std::ceil ((maxWindowMs * 0.001 + 0.01) * sampleRate));
}

void PitchShift::resetModule() noexcept
{
    cents.setCurrentAndTargetValue (100.0f * std::round (semitonesParam->load()) + fineParam->load());
    windowMs.setCurrentAndTargetValue (windowParam->load());
    spread.setCurrentAndTargetValue (spreadTarget());
    toneHz.setCurrentAndTargetValue (toneParam->load());
    toneCoeffs = Svf::coeffs (toneHz.getCurrentValue(), sampleRate);
    capture.reset();
    phase = {};

    for (auto& f : tone)
        f.reset();
}

float PitchShift::spreadTarget() const noexcept
{
    return juce::jlimit (0.0f, 25.0f, spreadParam->load() * 2.0f * getMacro());
}

void PitchShift::processWet (juce::dsp::AudioBlock<float> block) noexcept
{
    const auto numChannels = juce::jmin ((int) block.getNumChannels(), capture.getNumChannels());
    const auto numSamples = (int) block.getNumSamples();

    cents.setTargetValue (100.0f * std::round (semitonesParam->load()) + fineParam->load());
    windowMs.setTargetValue (windowParam->load());
    spread.setTargetValue (spreadTarget());
    toneHz.setTargetValue (toneParam->load());

    const auto minDelay = CaptureBuffer::minimumHermiteDelay;
    const auto filtered = toneParam->load() < 19900.0f;

    for (int i = 0; i < numSamples; ++i)
    {
        if (toneHz.isSmoothing() && i % controlInterval == 0)
            toneCoeffs = Svf::coeffs (toneHz.skip (juce::jmin (controlInterval, numSamples - i)), sampleRate);

        const auto c0 = cents.getNextValue();
        const auto window = (double) windowMs.getNextValue() * 0.001 * sampleRate;
        const auto halfSpread = 0.5f * spread.getNextValue();

        // Rapports de hauteur au taux de contrôle (32 échantillons) : les cents glissent sur 50 ms, l'écart est inaudible.
        if (i % controlInterval == 0)
            for (int c = 0; c < numChannels; ++c)
            {
                const auto channelCents = c0 + (numChannels == 2 ? (c == 0 ? -halfSpread : halfSpread) : 0.0f);
                ratios[(size_t) c] = std::exp2 ((double) channelCents / 1200.0);
            }

        for (int c = 0; c < numChannels; ++c)
            capture.write (c, block.getChannelPointer ((size_t) c)[i]);

        for (int c = 0; c < numChannels; ++c)
        {
            // Rapport de hauteur de ce canal (Spread : gauche plus bas, droite plus haut).
            const auto ratio = ratios[(size_t) c];
            auto& p = phase[(size_t) c];
            p += (1.0 - ratio) / window;
            p -= std::floor (p);

            // Deux têtes décalées d'une demi-fenêtre, mêlées en sinus² : gains complémentaires (somme = 1).
            float y = 0.0f;

            for (const auto offset : { 0.0, 0.5 })
            {
                auto headPhase = p + offset;
                headPhase -= std::floor (headPhase);
                const auto gain = DspUtils::fastSin2Pi (0.5f * (float) headPhase);  // sin (pi x phase)
                y += gain * gain * capture.readHermite (c, minDelay + headPhase * window);
            }

            auto& sample = block.getChannelPointer ((size_t) c)[i];
            sample = filtered ? tone[(size_t) c].lowPass (y, toneCoeffs) : y;
        }

        capture.advance();
    }
}
