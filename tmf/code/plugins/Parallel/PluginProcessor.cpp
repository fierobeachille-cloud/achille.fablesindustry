#include "PluginProcessor.h"
#include "PluginEditor.h"

ParallelProcessor::ParallelProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, &undoManager, "PARALLEL", Params::createLayout())
{
    for (int i = 0; i < Params::numModules; ++i)
    {
        const auto m = (Params::Module) i;
        auto& p = moduleParams[(size_t) i];
        p.mode = apvts.getRawParameterValue (Params::modeId (m));
        p.knob = apvts.getRawParameterValue (Params::knobId (m));
        p.level = apvts.getRawParameterValue (Params::levelId (m));
        p.on = apvts.getRawParameterValue (Params::onId (m));
    }

    delayDivision = apvts.getRawParameterValue (Params::delayDivision);
    duck = apvts.getRawParameterValue (Params::duck);
    width = apvts.getRawParameterValue (Params::width);
    comp = apvts.getRawParameterValue (Params::comp);
    output = apvts.getRawParameterValue (Params::output);
    delayToReverb = apvts.getRawParameterValue (Params::delayToReverb);
    duckSpeed = apvts.getRawParameterValue (Params::duckSpeed);
    throwParam = apvts.getRawParameterValue (Params::throwId);
    bypassParam = apvts.getRawParameterValue (Params::bypassId);

    for (auto* param : getParameters())
    {
        param->addListener (this);

        if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (param); ranged != nullptr)
        {
            if (ranged->getParameterID() == Params::throwId)
                throwIndex = param->getParameterIndex();
            else if (ranged->getParameterID() == Params::bypassId)
                bypassIndex = param->getParameterIndex();
        }
    }
}

ParallelProcessor::~ParallelProcessor()
{
    for (auto* param : getParameters())
        param->removeListener (this);
}

bool ParallelProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto in = layouts.getMainInputChannelSet(), out = layouts.getMainOutputChannelSet();
    const auto ok = [] (const juce::AudioChannelSet& s) { return s == juce::AudioChannelSet::mono() || s == juce::AudioChannelSet::stereo(); };

    // Mono -> mono, mono -> stéréo, stéréo -> stéréo (une voix mono peut être élargie). Pas de stéréo -> mono.
    return ok (in) && ok (out) && in.size() <= out.size();
}

void ParallelProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    rack.prepare (sampleRate, juce::jmax (16, samplesPerBlock));
    setLatencySamples (rack.getLatencySamples());
}

RackSettings ParallelProcessor::readSettings() noexcept
{
    RackSettings s;

    for (size_t i = 0; i < (size_t) Params::numModules; ++i)
    {
        const auto& p = moduleParams[i];
        s.mode[i] = juce::roundToInt (p.mode->load (std::memory_order_relaxed));
        s.knob[i] = p.knob->load (std::memory_order_relaxed);
        s.level[i] = p.level->load (std::memory_order_relaxed);
        s.on[i] = p.on->load (std::memory_order_relaxed) >= 0.5f;
    }

    s.delayDivision = juce::roundToInt (delayDivision->load (std::memory_order_relaxed));
    s.duck = duck->load (std::memory_order_relaxed);
    s.width = width->load (std::memory_order_relaxed);
    s.comp = comp->load (std::memory_order_relaxed);
    s.outputDb = output->load (std::memory_order_relaxed);
    s.delayToReverb = delayToReverb->load (std::memory_order_relaxed);
    s.duckFast = duckSpeed->load (std::memory_order_relaxed) >= 0.5f;
    s.throwOn = throwParam->load (std::memory_order_relaxed) >= 0.5f;
    s.solo = solo.load (std::memory_order_relaxed);
    s.bypass = bypassParam->load (std::memory_order_relaxed) >= 0.5f || hostBypassed.load (std::memory_order_relaxed);
    s.cutTails = cutRequest.exchange (false);
    return s;
}

void ParallelProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const auto numSamples = buffer.getNumSamples();
    const auto numIn = getTotalNumInputChannels(), numOut = getTotalNumOutputChannels();

    if (numSamples == 0 || numOut == 0)
        return;

    // Tempo de l'hôte (Delay au tempo). Sans tempo : la dernière valeur valide, sinon 120 BPM.
    TransportInfo transport;

    if (auto* head = getPlayHead())
        if (const auto position = head->getPosition())
        {
            if (const auto bpm = position->getBpm(); bpm.hasValue() && *bpm > 1.0)
                lastBpm = *bpm;

            if (const auto ppq = position->getPpqPosition(); ppq.hasValue())
            {
                transport.ppq = *ppq;
                transport.hasPosition = true;
            }

            transport.isPlaying = position->getIsPlaying();

            if (const auto sig = position->getTimeSignature(); sig.hasValue())
            {
                transport.timeSigNumerator = sig->numerator;
                transport.timeSigDenominator = sig->denominator;
            }
        }

    transport.bpm = lastBpm;

    if (numIn == 0)
    {
        buffer.clear();
        return;
    }

    rack.process (buffer.getArrayOfReadPointers(), numIn, buffer.getArrayOfWritePointers(), numOut, numSamples,
                  readSettings(), transport);

    for (int c = numOut; c < buffer.getNumChannels(); ++c)
        buffer.clear (c, 0, numSamples);
}

void ParallelProcessor::processBlockBypassed (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    hostBypassed = true;
    processBlock (buffer, midi);
    hostBypassed = false;
}

juce::AudioProcessorEditor* ParallelProcessor::createEditor()
{
    return new ParallelEditor (*this);
}

int ParallelProcessor::getNumPrograms() { return (int) Presets::factory().size(); }
int ParallelProcessor::getCurrentProgram() { return juce::jmax (0, presetIndex); }
void ParallelProcessor::setCurrentProgram (int index) { loadPreset (index); }

const juce::String ParallelProcessor::getProgramName (int index)
{
    const auto& presets = Presets::factory();
    return juce::isPositiveAndBelow (index, (int) presets.size()) ? juce::String (presets[(size_t) index].name) : juce::String();
}

juce::String ParallelProcessor::getPresetName() const
{
    const auto& presets = Presets::factory();

    if (juce::isPositiveAndBelow (presetIndex, (int) presets.size()))
        return presets[(size_t) presetIndex].name;

    return userPresetName.isNotEmpty() ? userPresetName : juce::String ("Custom");
}

juce::File ParallelProcessor::userPresetFolder()
{
    return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("FABLES AUDIO/Parallel/Presets");
}

juce::Array<juce::File> ParallelProcessor::getUserPresets()
{
    auto files = userPresetFolder().findChildFiles (juce::File::findFiles, false, "*.parallelpreset");
    std::sort (files.begin(), files.end(), [] (const juce::File& a, const juce::File& b)
               { return a.getFileNameWithoutExtension().compareIgnoreCase (b.getFileNameWithoutExtension()) < 0; });
    return files;
}

bool ParallelProcessor::saveUserPreset (const juce::String& name)
{
    const auto clean = juce::File::createLegalFileName (name.trim());

    if (clean.isEmpty())
        return false;

    juce::XmlElement xml ("ParallelPreset");
    xml.setAttribute ("name", clean);
    xml.setAttribute ("version", PARALLEL_VERSION);

    for (auto* param : getParameters())
        if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (param);
            ranged != nullptr && ranged->getParameterID() != Params::throwId && ranged->getParameterID() != Params::bypassId)
        {
            auto* e = xml.createNewChildElement ("PARAM");
            e->setAttribute ("id", ranged->getParameterID());
            e->setAttribute ("value", (double) ranged->convertFrom0to1 (ranged->getValue()));
        }

    const auto file = userPresetFolder().getChildFile (clean + ".parallelpreset");

    if (! file.getParentDirectory().createDirectory() || ! xml.writeTo (file))
        return false;

    presetIndex = -1;
    userPresetName = clean;
    presetModified = false;
    return true;
}

bool ParallelProcessor::loadUserPreset (const juce::File& file)
{
    const auto xml = juce::XmlDocument::parse (file);

    if (xml == nullptr || ! xml->hasTagName ("ParallelPreset"))
        return false;

    // Même chemin que les presets d'usine : un réglage absent du fichier revient à sa valeur par défaut.
    Presets::Preset preset { "", {} };

    for (auto* e : xml->getChildWithTagNameIterator ("PARAM"))
        preset.values.emplace_back (e->getStringAttribute ("id"), e->getDoubleAttribute ("value"));

    undoManager.beginNewTransaction ("Preset");
    applyingPreset = true;
    Presets::apply (apvts, preset);
    applyingPreset = false;
    presetIndex = -1;
    userPresetName = file.getFileNameWithoutExtension();
    presetModified = false;
    return true;
}

void ParallelProcessor::loadPreset (int index)
{
    const auto& presets = Presets::factory();

    if (! juce::isPositiveAndBelow (index, (int) presets.size()))
        return;

    undoManager.beginNewTransaction ("Preset");
    applyingPreset = true;
    Presets::apply (apvts, presets[(size_t) index]);
    applyingPreset = false;
    presetIndex = index;
    userPresetName.clear();
    presetModified = false;
}

void ParallelProcessor::switchAB()
{
    auto current = apvts.copyState();
    current.setProperty ("preset", presetIndex, nullptr);
    current.setProperty ("userPreset", userPresetName, nullptr);
    current.setProperty ("presetModified", presetModified.load(), nullptr);
    abStates[(size_t) abSlot] = current;
    abSlot = 1 - abSlot;
    auto& target = abStates[(size_t) abSlot];

    if (! target.isValid())
    {
        target = current.createCopy();
        return;
    }

    undoManager.beginNewTransaction ("A/B");
    applyingPreset = true;

    for (auto* param : getParameters())
        if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (param))
        {
            const auto id = ranged->getParameterID();
            const auto child = target.getChildWithProperty ("id", id);

            if (id == Params::throwId || id == Params::bypassId || ! child.isValid())
                continue;

            const auto value = ranged->convertTo0to1 ((float) (double) child.getProperty ("value"));

            if (ranged->getValue() != value)
            {
                ranged->beginChangeGesture();
                ranged->setValueNotifyingHost (value);
                ranged->endChangeGesture();
            }
        }

    applyingPreset = false;
    presetIndex = (int) target.getProperty ("preset", -1);
    userPresetName = target.getProperty ("userPreset", juce::String()).toString();
    presetModified = (bool) target.getProperty ("presetModified", false);
}

void ParallelProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("preset", presetIndex, nullptr);
    state.setProperty ("presetModified", presetModified.load(), nullptr);
    state.setProperty ("userPreset", userPresetName, nullptr);
    state.setProperty ("version", PARALLEL_VERSION, nullptr);

    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void ParallelProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
        {
            auto tree = juce::ValueTree::fromXml (*xml);
            presetIndex = (int) tree.getProperty ("preset", 0);
            userPresetName = tree.getProperty ("userPreset", juce::String()).toString();
            applyingPreset = true;
            apvts.replaceState (tree);

            // replaceState ne réécrit pas un paramètre dont la valeur arrondie n'a pas changé (ex. ON / OFF posé à 0,78 par
            // l'hôte, lu 1 dans l'arbre) : on resynchronise chaque paramètre sur la valeur exacte de l'état rechargé.
            for (auto* param : getParameters())
                if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (param))
                {
                    const auto target = ranged->convertTo0to1 (apvts.getRawParameterValue (ranged->getParameterID())->load());

                    if (ranged->getValue() != target)
                        ranged->setValueNotifyingHost (target);
                }

            applyingPreset = false;
            presetModified = (bool) tree.getProperty ("presetModified", false);
            undoManager.clearUndoHistory();
        }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new ParallelProcessor();
}
