#include "VintagePhaser.h"
#include "../../ui/fables/FablesTheme.h"

#include "../DspUtils.h"
#include "../ParamFormat.h"

namespace
{
    constexpr int controlInterval = 16;         // le balayage est recalculé tous les 16 échantillons, puis interpolé
    constexpr float maxDepthOctaves = 2.5f;     // Depth 100 % : ±2,5 octaves autour de Center
    constexpr float feedbackScale = 0.009f;     // Feedback 70 % -> 0,63 (même échelle qu'avant : les presets sonnent pareil)
    constexpr float maxFeedbackPercent = 70.0f; // spec §2 : -70 à +70 %
    constexpr float inputWarmth = 0.15f;        // pointe de saturation à l'entrée, façon étage analogique
    constexpr std::array<int, VintagePhaser::numTaps> tapStages { 4, 6, 8, 12 };
}

VintagePhaser::VintagePhaser()
    : EffectModule ("phaser", "Phaser", Fables::phaser)
{
    // Spec d'Anis §2. Stages : 0 = 4 étages, 1 = 6, 2 = 8, 3 = 12.
    declareModes ({
        { "Vintage", { { "stages", 0.0f }, { "rate", 0.35f }, { "depth", 55.0f }, { "feedback", 15.0f }, { "center", 800.0f },
                       { "stereo", 15.0f }, { "mix", 48.0f } } },
        { "Liquid", { { "stages", 2.0f }, { "rate", 0.22f }, { "depth", 70.0f }, { "feedback", 22.0f }, { "center", 1100.0f },
                      { "stereo", 70.0f }, { "mix", 50.0f } } },
        { "Resonant", { { "stages", 3.0f }, { "rate", 0.40f }, { "depth", 75.0f }, { "feedback", 55.0f }, { "center", 900.0f },
                        { "stereo", 55.0f }, { "mix", 50.0f } } },
    });

    declareMacro ("Amount");
    declareAmountModel();
    declareCategory (ModuleCategory::modulation);

    // Advanced : exactement les 8 contrôles de la spec.
    declareGroup ("Sweep", { "rate", "depth", "center", "stages" });
    declareGroup ("Color", { "feedback", "stereo", "mix", "output" });
}

void VintagePhaser::setTargets (bool immediately) noexcept
{
    // Amount (spec §2) : Depth x (0,55 + 0,45 a), Feedback x (0,70 + 0,30 a) ; Rate, Center, Stages, Stereo fixes.
    const auto a = juce::jlimit (0.0f, 1.0f, getAmount());
    const auto depthTarget = juce::jlimit (0.0f, 1.0f, depthParam->load() * 0.01f * (0.55f + 0.45f * a));
    const auto feedbackPercent = juce::jlimit (-maxFeedbackPercent, maxFeedbackPercent, feedbackParam->load());
    const auto feedbackTarget = feedbackPercent * feedbackScale * (0.70f + 0.30f * a);
    const auto rateTarget = juce::jlimit (0.05f, 8.0f, rateParam->load());
    const auto centreTarget = juce::jlimit (80.0f, 8000.0f, centreParam->load());

    if (immediately)
    {
        depth.setCurrentAndTargetValue (depthTarget);
        feedback.setCurrentAndTargetValue (feedbackTarget);
        stereo.setCurrentAndTargetValue (stereoParam->load() * 0.01f);
        rateHz.setCurrentAndTargetValue (rateTarget);
        centreHz.setCurrentAndTargetValue (centreTarget);
    }
    else
    {
        depth.setTargetValue (depthTarget);
        feedback.setTargetValue (feedbackTarget);
        stereo.setTargetValue (stereoParam->load() * 0.01f);
        rateHz.setTargetValue (rateTarget);
        centreHz.setTargetValue (centreTarget);
    }
}

void VintagePhaser::addModuleParameters (juce::AudioProcessorParameterGroup& group)
{
    addKnob (group, "rate", "Rate", ParamFormat::skewed (0.05f, 8.0f, 0.5f), 0.35f, ParamFormat::hz);
    addKnob (group, "depth", "Depth", 55.0f);
    addKnob (group, "feedback", "Feedback", juce::NormalisableRange<float> (-70.0f, 70.0f, 0.1f), 15.0f, ParamFormat::signedPercent);
    addKnob (group, "center", "Center", ParamFormat::skewed (80.0f, 8000.0f, 800.0f), 800.0f, ParamFormat::hz);
    addKnob (group, "stereo", "Stereo", 15.0f);
    addChoice (group, "stages", "Stages", { "4 stages", "6 stages", "8 stages", "12 stages" }, 0);
}

void VintagePhaser::attachModule (juce::AudioProcessorValueTreeState& apvts)
{
    stagesParam = apvts.getRawParameterValue (paramId ("stages"));
    rateParam = apvts.getRawParameterValue (paramId ("rate"));
    depthParam = apvts.getRawParameterValue (paramId ("depth"));
    feedbackParam = apvts.getRawParameterValue (paramId ("feedback"));
    centreParam = apvts.getRawParameterValue (paramId ("center"));
    stereoParam = apvts.getRawParameterValue (paramId ("stereo"));
}

void VintagePhaser::prepareModule (const juce::dsp::ProcessSpec& spec)
{
    sampleRate = spec.sampleRate;

    depth.reset (sampleRate, 0.1);
    feedback.reset (sampleRate, 0.05);
    stereo.reset (sampleRate, 0.2);
    rateHz.reset (sampleRate, 0.2);
    centreHz.reset (sampleRate, 0.1);

    tapCoeff = 1.0f - std::exp (-1.0f / (0.03f * (float) sampleRate));
}

float VintagePhaser::coeffFor (float lfo, float centre, float depthOctaves) const noexcept
{
    // Balayage exponentiel : même nombre d'octaves au-dessus et au-dessous de Center.
    const auto hz = juce::jlimit (20.0f, (float) sampleRate * 0.45f, centre * std::exp2 (lfo * depthOctaves));
    const auto g = std::tan (juce::MathConstants<float>::pi * hz / (float) sampleRate);
    return g / (1.0f + g);
}

void VintagePhaser::resetModule() noexcept
{
    setTargets (true);

    lfoPhase = 0.0f;
    controlCountdown = 0;

    for (size_t c = 0; c < channels.size(); ++c)
    {
        auto& channel = channels[c];
        channel.state.fill (0.0f);
        channel.lastOut = 0.0f;
        channel.coeff = coeffFor (DspUtils::fastSin2Pi (lfoPhase + (c == 1 ? 0.5f * stereo.getCurrentValue() : 0.0f)),
                                  centreHz.getCurrentValue(), depth.getCurrentValue() * maxDepthOctaves);
        channel.coeffStep = 0.0f;
    }

    const auto activeTap = juce::jlimit (0, numTaps - 1, (int) stagesParam->load());

    for (int t = 0; t < numTaps; ++t)
        tapGains[(size_t) t] = t == activeTap ? 1.0f : 0.0f;
}

void VintagePhaser::processWet (juce::dsp::AudioBlock<float> block) noexcept
{
    setTargets (false);

    const auto activeTap = juce::jlimit (0, numTaps - 1, (int) stagesParam->load());
    const auto numChannels = juce::jmin ((int) block.getNumChannels(), (int) channels.size());
    const auto secondsPerSample = 1.0f / (float) sampleRate;

    for (size_t i = 0; i < block.getNumSamples(); ++i)
    {
        const auto depthNow = depth.getNextValue();
        const auto feedbackNow = feedback.getNextValue();
        const auto stereoNow = stereo.getNextValue();
        const auto rateNow = rateHz.getNextValue();
        const auto centreNow = centreHz.getNextValue();

        // Point de contrôle : on calcule où le balayage doit être dans 16 échantillons, puis on y glisse.
        if (--controlCountdown <= 0)
        {
            controlCountdown = controlInterval;
            const auto phaseAhead = lfoPhase + rateNow * secondsPerSample * (float) controlInterval;

            for (int c = 0; c < numChannels; ++c)
            {
                auto& channel = channels[(size_t) c];
                const auto lfo = DspUtils::fastSin2Pi (phaseAhead + (c == 1 ? 0.5f * stereoNow : 0.0f));
                const auto target = coeffFor (lfo, centreNow, depthNow * maxDepthOctaves);
                channel.coeffStep = (target - channel.coeff) / (float) controlInterval;
            }
        }

        DspUtils::advancePhase (lfoPhase, rateNow * secondsPerSample);

        for (int t = 0; t < numTaps; ++t)
            tapGains[(size_t) t] += tapCoeff * ((t == activeTap ? 1.0f : 0.0f) - tapGains[(size_t) t]);

        // Les encoches résonnent avec le feedback : on reprend un peu de niveau.
        const auto makeUp = 1.0f - 0.3f * std::abs (feedbackNow);

        for (int c = 0; c < numChannels; ++c)
        {
            auto& channel = channels[(size_t) c];
            auto* data = block.getChannelPointer ((size_t) c);

            channel.coeff += channel.coeffStep;
            const auto G = channel.coeff;

            const auto in = data[i];
            auto x = in + inputWarmth * (DspUtils::softClip (in) - in) + feedbackNow * DspUtils::softClip (channel.lastOut);

            float out = 0.0f;
            int tap = 0;

            for (int stage = 0; stage < maxStages; ++stage)
            {
                // Passe-tout du 1er ordre (forme TPT : stable même quand le balayage va vite).
                auto& s = channel.state[(size_t) stage];
                const auto v = (x - s) * G;
                const auto lp = v + s;
                s = lp + v;
                x = 2.0f * lp - x;

                if (tap < numTaps && stage + 1 == tapStages[(size_t) tap])
                    out += tapGains[(size_t) tap++] * x;
            }

            channel.lastOut = out;
            data[i] = out * makeUp;
        }
    }
}
