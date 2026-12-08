#include "SingleProcessor.h"
#include "SingleEditor.h"

TransportInfo readTransport (juce::AudioPlayHead* playHead)
{
    TransportInfo transport;

    if (playHead == nullptr)
        return transport;

    if (const auto position = playHead->getPosition())
    {
        if (const auto bpm = position->getBpm())
            transport.bpm = *bpm;

        if (const auto ppq = position->getPpqPosition())
        {
            transport.ppq = *ppq;
            transport.hasPosition = true;
        }

        transport.isPlaying = position->getIsPlaying();

        if (const auto sig = position->getTimeSignature(); sig.hasValue() && sig->numerator > 0 && sig->denominator > 0)
        {
            transport.timeSigNumerator = sig->numerator;
            transport.timeSigDenominator = sig->denominator;
        }
    }

    return transport;
}

SingleProcessor::SingleProcessor (SingleSpec s)
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      spec (std::move (s)),
      module (spec.createModule()),
      ownAmount (! module->getInfo().amountModel && module->getInfo().macroParamId.isNotEmpty()),
      state (*this, nullptr, "STATE", createLayout())
{
    module->attach (state);
    amountParam = ownAmount ? state.getRawParameterValue ("amount") : nullptr;
    if (ownAmount)
        if (auto* m = state.getParameter (getInfo().macroParamId))
            m->setValueNotifyingHost (m->convertTo0to1 (50.0f));
    onParam = dynamic_cast<juce::AudioParameterBool*> (state.getParameter (module->getInfo().onParamId));

    // Le module est toujours allumé dans un plugin seul (le bypass est celui de l'hôte).
    if (onParam != nullptr)
        *onParam = true;

    if (getNumModes() > 0)
        selectMode (0);
}

juce::AudioProcessorValueTreeState::ParameterLayout SingleProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    module->addParameters (layout);
    // (ownAmount n'est pas encore initialisé ici : même calcul, depuis le module.)
    if (! module->getInfo().amountModel && module->getInfo().macroParamId.isNotEmpty())
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "amount", 1 }, "Amount",
                        juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 100.0f,
                        juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return juce::String (juce::roundToInt (v)) + " %"; }).withLabel ("%")));
    return layout;
}

juce::String SingleProcessor::getAmountLabel() const
{
    if (spec.bigKnobLabel.isNotEmpty())
        return spec.bigKnobLabel;
    return ownAmount ? juce::String ("Amount") : getInfo().macroName;
}

void SingleProcessor::selectMode (int index)
{
    const auto& info = getInfo();

    if (! juce::isPositiveAndBelow (index, (int) info.modes.size()))
        return;

    auto set = [this] (const juce::String& id, float value)
    {
        if (auto* p = state.getParameter (id))
            p->setValueNotifyingHost (p->convertTo0to1 (value));
    };

    set (info.modeParamId, (float) index);

    for (const auto& [suffix, value] : info.modes[(size_t) index].values)
        set (module->paramId (suffix), value);
}

int SingleProcessor::getModeIndex() const
{
    const auto& info = module->getInfo();

    if (info.modeParamId.isEmpty())
        return -1;

    if (auto* v = state.getRawParameterValue (info.modeParamId))
        return juce::roundToInt (v->load());

    return -1;
}

bool SingleProcessor::isModifiedFromMode() const
{
    const auto& info = module->getInfo();
    const auto index = getModeIndex();

    if (! juce::isPositiveAndBelow (index, (int) info.modes.size()))
        return false;

    for (const auto& [suffix, value] : info.modes[(size_t) index].values)
        if (auto* p = state.getParameter (module->paramId (suffix)))
            if (std::abs (p->convertFrom0to1 (p->getValue()) - value) > 0.02f * juce::jmax (1.0f, std::abs (value)))
                return true;

    return false;
}

const juce::String SingleProcessor::getProgramName (int index)
{
    const auto& modes = getInfo().modes;
    return juce::isPositiveAndBelow (index, (int) modes.size()) ? modes[(size_t) index].name : juce::String ("Default");
}

void SingleProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    const auto channels = (juce::uint32) juce::jmax (1, getTotalNumOutputChannels());
    module->prepare ({ sampleRate, (juce::uint32) samplesPerBlock, channels });
    setLatencySamples (module->getLatencySamples());

    dryBuffer.setSize ((int) channels, samplesPerBlock);
    amountRamp.assign ((size_t) samplesPerBlock, 0.0f);
    dryDelay.assign (channels, std::vector<float> ((size_t) (sampleRate * 2.0) + (size_t) samplesPerBlock, 0.0f));
    dryDelayPos = 0;
    amountGain.reset (sampleRate, 0.03);
    if (amountParam != nullptr)
        amountGain.setCurrentAndTargetValue (std::pow (juce::jlimit (0.0f, 1.0f, amountParam->load() * 0.01f), 0.85f));
}

bool SingleProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto& out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;
    return layouts.getMainInputChannelSet() == out;
}

void SingleProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const auto numChannels = juce::jmin (buffer.getNumChannels(), getTotalNumOutputChannels());
    const auto numSamples = buffer.getNumSamples();

    for (int ch = getTotalNumInputChannels(); ch < buffer.getNumChannels(); ++ch)
        buffer.clear (ch, 0, numSamples);

    if (onParam != nullptr && ! onParam->get())
        *onParam = true;

    float in = 0.0f;
    for (int ch = 0; ch < numChannels; ++ch)
        in = juce::jmax (in, buffer.getMagnitude (ch, 0, numSamples));

    module->setTransport (readTransport (getPlayHead()));

    // Macro du module tenue à 50 % quand le socle porte son propre Amount.
    if (ownAmount)
        if (auto* m = state.getRawParameterValue (getInfo().macroParamId); m != nullptr && std::abs (m->load() - 50.0f) > 0.01f)
            if (auto* mp = state.getParameter (getInfo().macroParamId))
                mp->setValueNotifyingHost (mp->convertTo0to1 (50.0f));

    const bool crossfade = ownAmount && dryBuffer.getNumSamples() >= numSamples && (int) amountRamp.size() >= numSamples && (int) dryDelay.size() >= numChannels;
    if (crossfade)
        for (int ch = 0; ch < numChannels; ++ch)
            dryBuffer.copyFrom (ch, 0, buffer, ch, 0, numSamples);

    juce::dsp::AudioBlock<float> block (buffer.getArrayOfWritePointers(), (size_t) numChannels, (size_t) numSamples);
    module->process (block);

    if (crossfade)
    {
        // Sec retardé de la latence du module (anneau), puis fondu sec / module.
        const int size = (int) dryDelay[0].size();
        const int lat = juce::jlimit (0, size - numSamples - 1, module->getLatencySamples());
        amountGain.setTargetValue (std::pow (juce::jlimit (0.0f, 1.0f, amountParam->load() * 0.01f), 0.85f));
        const bool moving = amountGain.isSmoothing();
        const float g0 = amountGain.getCurrentValue();
        auto& gains = amountRamp;   // préparé dans prepareToPlay : aucune allocation sur le thread audio
        if (moving)
            for (int i = 0; i < numSamples; ++i) gains[(size_t) i] = amountGain.getNextValue();
        for (int ch = 0; ch < numChannels; ++ch)
        {
            auto& ring = dryDelay[(size_t) ch];
            const float* dry = dryBuffer.getReadPointer (ch);
            float* out = buffer.getWritePointer (ch);
            for (int i = 0; i < numSamples; ++i)
            {
                const int w = (dryDelayPos + i) % size;
                ring[(size_t) w] = dry[i];
                const float d = ring[(size_t) ((w - lat + size) % size)];
                const float g = moving ? gains[(size_t) i] : g0;
                out[i] = g >= 1.0f ? out[i] : g <= 0.0f ? d : d + (out[i] - d) * g;
            }
        }
        dryDelayPos = (dryDelayPos + numSamples) % size;
    }

    // Garde-fou : jamais de valeur non finie vers l'hôte.
    bool finite = true;
    for (int ch = 0; ch < numChannels && finite; ++ch)
    {
        const auto* d = buffer.getReadPointer (ch);
        for (int i = 0; i < numSamples; ++i)
            if (! std::isfinite (d[i])) { finite = false; break; }
    }
    if (! finite)
    {
        module->reset();
        buffer.clear();
    }

    float out = 0.0f;
    for (int ch = 0; ch < numChannels; ++ch)
        out = juce::jmax (out, buffer.getMagnitude (ch, 0, numSamples));

    inputPeak.store (juce::jmax (in, inputPeak.load (std::memory_order_relaxed)), std::memory_order_relaxed);
    outputPeak.store (juce::jmax (out, outputPeak.load (std::memory_order_relaxed)), std::memory_order_relaxed);

    if (getLatencySamples() != module->getLatencySamples())
        setLatencySamples (module->getLatencySamples());
}

juce::AudioProcessorEditor* SingleProcessor::createEditor()
{
    return new SingleEditor (*this);
}

void SingleProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = state.copyState().createXml())
        copyXmlToBinary (*xml, destData);
}

void SingleProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (state.state.getType()))
            state.replaceState (juce::ValueTree::fromXml (*xml));

    // Réaligne chaque paramètre sur la valeur restaurée (sinon un booléen tenu à une valeur intermédiaire, ex. 0,4,
    // ne bouge pas : l'APVTS le croit déjà à 0).
    for (auto* prm : getParameters())
        if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (prm))
            if (auto* v = state.getRawParameterValue (r->getParameterID()))
                if (std::abs (r->getValue() - r->convertTo0to1 (v->load())) > 1.0e-6f)
                    r->setValueNotifyingHost (r->convertTo0to1 (v->load()));

    if (onParam != nullptr)
        *onParam = true;
}
