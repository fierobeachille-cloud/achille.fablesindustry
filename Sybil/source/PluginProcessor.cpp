#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    using Float = juce::AudioParameterFloat;
    using Bool = juce::AudioParameterBool;
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    auto add = [&layout] (const char* id, const char* name, float lo, float hi, float def, const char* unit, int decimals)
    {
        layout.add (std::make_unique<Float> (juce::ParameterID { id, 1 }, juce::String::fromUTF8 (name),
                                             juce::NormalisableRange<float> (lo, hi, 0.1f), def,
                                             juce::AudioParameterFloatAttributes()
                                                 .withLabel (unit)
                                                 .withStringFromValueFunction ([unit, decimals] (float v, int)
                                                                               { return (decimals == 0 ? juce::String (juce::roundToInt (v)) : juce::String (v, decimals).replaceCharacter ('.', ',')) + " " + unit; })
                                                 .withValueFromStringFunction ([] (const juce::String& s) { return s.replaceCharacter (',', '.').getFloatValue(); })));
    };
    add ("amount", "Dose", 0.0f, 100.0f, 50.0f, "%", 0);
    add ("transients", "Transitoires", 0.0f, 100.0f, 50.0f, "%", 0);
    add ("sensitivity", "Sensibilité", -6.0f, 6.0f, 0.0f, "dB", 1);
    add ("range", "Baisse max", 1.0f, 24.0f, 12.0f, "dB", 1);
    add ("focus", "Focus", 0.0f, 100.0f, 30.0f, "%", 0);
    add ("fade", "Fondu", 1.0f, 20.0f, 5.0f, "ms", 1);
    layout.add (std::make_unique<Bool> (juce::ParameterID { "delta", 1 }, juce::String::fromUTF8 ("Écouter le retiré"), false));
    layout.add (std::make_unique<Bool> (juce::ParameterID { "bypass", 1 }, "Bypass", false));
    return layout;
}
}

SybilProcessor::SybilProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo()).withOutput ("Output", juce::AudioChannelSet::stereo())),
      state (*this, nullptr, "Sybil", createLayout()),
      amount (state.getRawParameterValue ("amount")), transients (state.getRawParameterValue ("transients")),
      sensitivity (state.getRawParameterValue ("sensitivity")), range (state.getRawParameterValue ("range")),
      focus (state.getRawParameterValue ("focus")), fade (state.getRawParameterValue ("fade")), delta (state.getRawParameterValue ("delta")),
      bypass (state.getParameter ("bypass"))
{
}

bool SybilProcessor::isBusesLayoutSupported (const BusesLayout& layout) const
{
    const auto out = layout.getMainOutputChannelSet();
    return out == layout.getMainInputChannelSet() && (out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo());
}

void SybilProcessor::prepareToPlay (double sampleRate, int)
{
    rate = sampleRate;
    engine.prepare (sampleRate);
    {
        const juce::SpinLock::ScopedLockType lock (profileLock);
        if (! publishPending)
            engine.setProfile (sharedProfile);
        profilePending = false;
    }
    setLatencySamples (engine.getLatency());
    expectedTime = -1;
    outputPosition = 0;
}

void SybilProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();

    if (const juce::SpinLock::ScopedTryLockType lock (profileLock); lock.isLocked())
    {
        if (profilePending)
        {
            if (engine.isListening())
                engine.cancelListening();
            engine.setProfile (sharedProfile);
            profilePending = publishPending = false;
        }
        else if (publishPending)
        {
            sharedProfile = engine.getProfile();
            publishPending = false;
            ++profileVersion;
        }
    }

    auto finish = [this]
    {
        if (engine.finishListening())
            publishPending = true;
        else
            listenFailed = true;
    };
    switch (command.exchange (0))
    {
        case 1: engine.startListening(); listenFailed = false; break;
        case 2: if (engine.isListening()) finish(); break;
        case 3: if (engine.isListening()) engine.cancelListening(); break;
        default: break;
    }

    // Saut de lecture : on repart du niveau appris, pour le même résultat à chaque passage.
    if (auto* head = getPlayHead())
        if (const auto position = head->getPosition(); position && position->getIsPlaying())
            if (const auto time = position->getTimeInSamples())
            {
                if (*time != expectedTime && ! engine.isListening())
                    engine.resetReference();
                expectedTime = *time + n;
            }

    const bool active = engine.getProfile().ready && ! engine.isListening() && bypass->getValue() < 0.5f;
    sybil::Settings s;
    s.amount = active ? amount->load() * 0.01f : 0.0f;
    s.transients = transients->load() * 0.01f;
    s.sensitivity = sensitivity->load();
    s.rangeDb = range->load();
    s.focus = focus->load() * 0.01f;
    s.fadeMs = fade->load();
    s.delta = active && delta->load() > 0.5f;
    engine.setSettings (s);

    if (const int channels = buffer.getNumChannels(); channels > 0 && n > 0)
        engine.process (buffer.getWritePointer (0), channels > 1 ? buffer.getWritePointer (1) : nullptr, n);

    if (engine.isListening() && engine.getListenProgress() >= 1.0f)
        finish();
    listening = engine.isListening();
    progress = engine.getListenProgress();
    essCount = engine.getEssCount();
    outputPosition = engine.getPosition() - engine.getLatency();
}

sybil::Profile SybilProcessor::getProfile() const
{
    const juce::SpinLock::ScopedLockType lock (profileLock);
    return sharedProfile;
}

void SybilProcessor::getStateInformation (juce::MemoryBlock& data)
{
    auto tree = state.copyState();
    const auto p = getProfile();
    tree.setProperty ("ready", p.ready, nullptr);
    tree.setProperty ("voiceDb", p.voiceDb, nullptr);
    tree.setProperty ("splitDb", p.splitDb, nullptr);
    tree.setProperty ("essDb", p.essDb, nullptr);
    tree.setProperty ("essHz", p.essHz, nullptr);
    tree.setProperty ("heardEss", p.heardEss, nullptr);
    if (const auto xml = tree.createXml())
        copyXmlToBinary (*xml, data);
}

void SybilProcessor::setStateInformation (const void* data, int size)
{
    const auto xml = getXmlFromBinary (data, size);
    if (xml == nullptr || ! xml->hasTagName (state.state.getType()))
        return;
    const auto tree = juce::ValueTree::fromXml (*xml);
    state.replaceState (tree);
    auto read = [&tree] (const char* id, float fallback, float lo, float hi)
    {
        const auto v = (float) tree.getProperty (id, fallback);
        return std::isfinite (v) ? juce::jlimit (lo, hi, v) : fallback;
    };
    sybil::Profile p;
    p.ready = (bool) tree.getProperty ("ready", false);
    p.voiceDb = read ("voiceDb", p.voiceDb, -70.0f, 10.0f);
    p.splitDb = read ("splitDb", p.splitDb, -3.0f, 6.0f);
    p.essDb = read ("essDb", p.essDb, -40.0f, 20.0f);
    p.essHz = read ("essHz", p.essHz, 2500.0f, 16000.0f);
    p.heardEss = (bool) tree.getProperty ("heardEss", true);   // absent des projets d'avant la 0.3
    {
        const juce::SpinLock::ScopedLockType lock (profileLock);
        sharedProfile = p;
        profilePending = true;
    }
    ++profileVersion;
}

juce::AudioProcessorEditor* SybilProcessor::createEditor() { return new SybilEditor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new SybilProcessor(); }
