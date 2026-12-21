#include "EffectModule.h"

EffectModule::EffectModule (juce::String id, juce::String name, juce::Colour colour)
{
    info.id = std::move (id);
    info.name = std::move (name);
    info.colour = colour;
    info.onParamId = paramId ("on");
    info.mixParamId = paramId ("mix");
}

void EffectModule::addKnob (juce::AudioProcessorParameterGroup& group, const juce::String& suffix,
                            const juce::String& label, float defaultPercent)
{
    addKnob (group, suffix, label, juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), defaultPercent,
             [] (float value) { return juce::String (juce::roundToInt (value)) + "%"; });
}

void EffectModule::addKnob (juce::AudioProcessorParameterGroup& group, const juce::String& suffix,
                            const juce::String& label, juce::NormalisableRange<float> range, float defaultValue,
                            std::function<juce::String (float)> valueToText)
{
    group.addChild (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { paramId (suffix), 1 },
        info.name + " " + label,
        range,
        defaultValue,
        juce::AudioParameterFloatAttributes().withStringFromValueFunction (
            [toText = std::move (valueToText)] (float value, int) { return toText (value); })));

    info.controls.push_back ({ paramId (suffix), label, ControlSpec::Kind::knob, range.start < 0.0f && range.end > 0.0f });
}

void EffectModule::addChoice (juce::AudioProcessorParameterGroup& group, const juce::String& suffix,
                              const juce::String& label, const juce::StringArray& choices, int defaultIndex)
{
    group.addChild (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { paramId (suffix), 1 },
        info.name + " " + label,
        choices,
        defaultIndex));

    info.controls.push_back ({ paramId (suffix), label, ControlSpec::Kind::choice });
}

void EffectModule::declareModes (std::vector<ModeSpec> modes)
{
    info.modes = std::move (modes);
    info.modeParamId = paramId ("mode");
}

void EffectModule::declareMacro (const juce::String& name)
{
    info.macroName = name;
    info.macroParamId = paramId ("macro");
}

void EffectModule::addParameters (juce::AudioProcessorValueTreeState::ParameterLayout& layout)
{
    auto group = std::make_unique<juce::AudioProcessorParameterGroup> (info.id, info.name, " | ");

    group->addChild (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { info.onParamId, 1 }, info.name + " On", false));

    addModuleParameters (*group);
    addKnob (*group, "mix", "Mix", getDefaultMix());

    // Modèle Amount (v13 P1) : Output du module, après le Mix.
    if (info.amountModel)
        addKnob (*group, "output", "Output", juce::NormalisableRange<float> (outputRangeDb.getStart(), outputRangeDb.getEnd(), 0.1f), 0.0f,
                 [] (float v) { return (v > 0.05f ? "+" : "") + juce::String (v, 1) + " dB"; });

    // Macro nommée : automatisable, agit en direct dans le traitement (50 % = réglages avancés tels quels).
    // Modèle Amount : 100 % par défaut (= réglages Advanced), 0 % = sec.
    if (info.macroParamId.isNotEmpty())
        group->addChild (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { info.macroParamId, 1 }, info.name + " " + info.macroName,
            juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), info.amountModel ? 100.0f : 50.0f,
            juce::AudioParameterFloatAttributes().withStringFromValueFunction (
                [] (float value, int) { return juce::String (juce::roundToInt (value)) + "%"; })));

    // Mode cranté : un « mini preset » du module, choisi à la souris. Pas automatisable (il réécrit les réglages avancés).
    if (info.modeParamId.isNotEmpty())
    {
        juce::StringArray names;

        for (const auto& mode : info.modes)
            names.add (mode.name);

        group->addChild (std::make_unique<juce::AudioParameterChoice> (
            juce::ParameterID { info.modeParamId, 1 }, info.name + " Mode", names, 0,
            juce::AudioParameterChoiceAttributes().withAutomatable (false)));
    }

    layout.add (std::move (group));
}

void EffectModule::attach (juce::AudioProcessorValueTreeState& apvts)
{
    onParam = apvts.getRawParameterValue (info.onParamId);
    mixParam = apvts.getRawParameterValue (info.mixParamId);

    if (info.macroParamId.isNotEmpty())
        macroParam = apvts.getRawParameterValue (info.macroParamId);

    if (info.amountModel)
        outputParam = apvts.getRawParameterValue (paramId ("output"));

    attachModule (apvts);
}

void EffectModule::prepare (const juce::dsp::ProcessSpec& spec)
{
    prepareModule (spec);
    latency = getModuleLatency();

    dryBuffer.setSize ((int) spec.numChannels, (int) spec.maximumBlockSize);
    dryDelay.prepare ((int) spec.numChannels, (int) spec.maximumBlockSize, latency);

    wetAmount.reset (spec.sampleRate, 0.03);
    outputGain.reset (spec.sampleRate, 0.03);
    inputFadeStep = (float) (1.0 / (inputFadeSeconds * spec.sampleRate));
    reset();
}

void EffectModule::reset() noexcept
{
    const bool on = onParam->load() >= 0.5f;
    wetAmount.setCurrentAndTargetValue (on ? effectiveMix() : 0.0f);

    if (outputParam != nullptr)
        outputGain.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (outputParam->load()));
    wetWasActive = on;
    dryDelay.reset();
    resetModule();
}

void EffectModule::process (juce::dsp::AudioBlock<float> block) noexcept
{
    const auto numChannels = (int) juce::jmin (block.getNumChannels(), (size_t) dryBuffer.getNumChannels());
    const auto numSamples = (int) block.getNumSamples();

    const bool on = onParam->load() >= 0.5f;
    wetAmount.setTargetValue (on ? effectiveMix() : 0.0f);

    const bool wetActive = on || wetAmount.isSmoothing();

    // Module éteint : le signal passe tel quel (retardé de la latence du module s'il en a une, pour que
    // la latence totale du rack reste fixe). Copies mémoire seulement : un module éteint ne coûte presque rien.
    if (! wetActive)
    {
        wetWasActive = false;

        if (latency > 0)
        {
            for (int ch = 0; ch < numChannels; ++ch)
                dryDelay.process (ch, block.getChannelPointer ((size_t) ch), block.getChannelPointer ((size_t) ch), numSamples);

            dryDelay.advance (numSamples);
        }

        return;
    }

    // Signal dry, retardé de la latence du module pour rester en phase avec le wet.
    for (int ch = 0; ch < numChannels; ++ch)
        dryDelay.process (ch, block.getChannelPointer ((size_t) ch), dryBuffer.getWritePointer (ch), numSamples);

    dryDelay.advance (numSamples);

    // Repart d'un état propre quand on rallume le module. Son entrée monte alors en fondu (courbe en S) : les lignes à
    // retard enregistrent un début doux, et le wet n'apparaît pas d'un coup au bout du temps de retard (le son jouait
    // déjà quand la ligne a commencé à enregistrer).
    if (! wetWasActive)
    {
        resetModule();
        inputFade = 0.0f;
    }

    wetWasActive = true;

    if (inputFade < 1.0f)
    {
        for (int i = 0; i < numSamples; ++i)
        {
            inputFade = juce::jmin (1.0f, inputFade + inputFadeStep);
            const auto shaped = inputFade * inputFade * (3.0f - 2.0f * inputFade);

            for (int ch = 0; ch < numChannels; ++ch)
                block.getChannelPointer ((size_t) ch)[i] *= shaped;
        }
    }

    processWet (block);

    // Niveau pour les lumières de l'interface (brief v10) : crête du wet, pondérée par le Mix. Une passe SIMD par canal.
    {
        float peak = 0.0f;

        for (int ch = 0; ch < numChannels; ++ch)
        {
            const auto range = juce::FloatVectorOperations::findMinAndMax (block.getChannelPointer ((size_t) ch), numSamples);
            peak = juce::jmax (peak, std::abs (range.getStart()), std::abs (range.getEnd()));
        }

        peak *= wetAmount.getTargetValue();

        if (peak > outputPeak.load (std::memory_order_relaxed))
            outputPeak.store (peak, std::memory_order_relaxed);
    }

    const auto law = getMixLaw();

    // Les trois lois sont douces aux deux bouts : pas de clic quand on allume ou éteint.
    auto gainsFor = [law] (float wet, float& dryGain, float& wetGain)
    {
        switch (law)
        {
            case MixLaw::equalPower:
            {
                const auto angle = wet * juce::MathConstants<float>::halfPi;
                dryGain = std::cos (angle);
                wetGain = std::sin (angle);
                break;
            }

            case MixLaw::phaseCancel:
            {
                // Dry et wet en phase aléatoire perdent en moyenne (1 - w)² + w² de puissance : on la rend.
                const auto compensation = 1.0f / std::sqrt ((1.0f - wet) * (1.0f - wet) + wet * wet);
                dryGain = (1.0f - wet) * compensation;
                wetGain = wet * compensation;
                break;
            }

            case MixLaw::linear:
            default:
                dryGain = 1.0f - wet;
                wetGain = wet;
                break;
        }
    };

    const bool moving = wetAmount.isSmoothing();
    float dryGain = 1.0f, wetGain = 0.0f;
    gainsFor (wetAmount.getCurrentValue(), dryGain, wetGain);

    for (int i = 0; i < numSamples; ++i)
    {
        if (moving)
            gainsFor (wetAmount.getNextValue(), dryGain, wetGain);

        for (int ch = 0; ch < numChannels; ++ch)
        {
            auto* out = block.getChannelPointer ((size_t) ch);
            out[i] = dryGain * dryBuffer.getSample (ch, i) + wetGain * out[i];
        }
    }

    // Modèle Amount : Output du module (lissé). À 0 dB et immobile, rien n'est touché (Amount 0 % reste sec exact).
    if (outputParam != nullptr)
    {
        outputGain.setTargetValue (juce::Decibels::decibelsToGain (outputParam->load()));

        if (outputGain.isSmoothing() || outputGain.getTargetValue() != 1.0f)
            for (int i = 0; i < numSamples; ++i)
            {
                const auto g = outputGain.getNextValue();

                for (int ch = 0; ch < numChannels; ++ch)
                    block.getChannelPointer ((size_t) ch)[i] *= g;
            }
    }
}

// Mix effectif : le Mix des réglages avancés ; modèle Amount : Mix x Amount^0,85 (0 % = sec exact, 100 % = Mix).
float EffectModule::effectiveMix() const noexcept
{
    const auto mix = mixParam->load() * 0.01f;
    return info.amountModel ? mix * std::pow (juce::jlimit (0.0f, 1.0f, getAmount()), 0.85f) : mix;
}
