#include "ThrowzProcessor.h"
#include "ThrowzEditor.h"
#include "single/SingleProcessor.h"   // readTransport

using namespace thz;

namespace
{
    constexpr float pi = 3.14159265358979323846f;
    const juce::StringArray modeNames { "Plate", "Hall", "Cloud", "Echo", "Ping", "Echo+Verb" };

    juce::StringArray divisionNames()
    {
        juce::StringArray s;
        for (const auto& d : ekz::divisions())
            s.add (d.name);
        return s;
    }

    bool isReverbMode (Mode m) noexcept { return m == Mode::plate || m == Mode::hall || m == Mode::cloud; }
    bool usesEcho (Mode m) noexcept { return m == Mode::echo || m == Mode::ping || m == Mode::echoVerb; }

    // Rampe linéaire vers une cible (atteint exactement 0 et 1 : pas de reste qui empêcherait le « sec exact »).
    inline void ramp (float& v, float target, float up, float down) noexcept
    {
        v = v < target ? juce::jmin (target, v + up) : juce::jmax (target, v - down);
    }

    template <typename Fn>
    void forEachPresetValue (const Preset& p, Fn&& fn)
    {
        fn ("mode", (float) (int) p.mode);
        fn ("division", (float) p.division);
        fn ("length", p.length);
        fn ("lowcut", p.lowCut);
        fn ("highcut", p.highCut);
        fn ("duck", p.duck);
        fn ("width", p.width);
        fn ("swell", p.swell);
        fn ("level", p.level);
        fn ("drycut", p.dryCut);
        fn ("reverse", p.reverse ? 1.0f : 0.0f);
        fn ("always", p.always ? 1.0f : 0.0f);
    }
}

// Divisions : 0 1/16, 1 1/8T, 2 1/16D, 3 1/8, 4 1/4T, 5 1/8D, 6 1/4, 7 1/2T, 8 1/4D, 9 1/2, 10 1/1.
const std::vector<Preset>& thz::factoryPresets()
{
    static const std::vector<Preset> presets
    {
        //  nom               mode            div len  lowcut highcut duck width swell level dry  reverse always
        { "Vocal Throw",    Mode::plate,    6, 55.0f, 250.0f, 9000.0f,  30.0f, 110.0f, 10.0f,  0.0f,  0.0f, false, false },
        { "Hall Throw",     Mode::hall,     6, 60.0f, 300.0f, 8000.0f,  25.0f, 120.0f, 20.0f,  0.0f,  0.0f, false, false },
        { "Tape Throw",     Mode::echo,     5, 55.0f, 350.0f, 6000.0f,  35.0f, 100.0f,  5.0f,  0.0f,  0.0f, false, false },
        { "Ping Pong",      Mode::ping,     3, 45.0f, 300.0f, 9000.0f,  40.0f, 130.0f,  5.0f, -1.0f,  0.0f, false, false },
        { "Echo Into Verb", Mode::echoVerb, 6, 50.0f, 300.0f, 8000.0f,  30.0f, 120.0f, 10.0f,  0.0f,  0.0f, false, false },
        { "Reverse Swell",  Mode::hall,     6, 65.0f, 250.0f, 9000.0f,   0.0f, 120.0f, 10.0f,  0.0f,  0.0f, true,  false },
        { "Reverse Echo",   Mode::echo,     6, 60.0f, 300.0f, 7000.0f,   0.0f, 110.0f,  5.0f,  0.0f,  0.0f, true,  false },
        { "Last Word",      Mode::cloud,    9, 70.0f, 200.0f, 10000.0f,  0.0f, 140.0f, 30.0f,  0.0f, 60.0f, false, false },
        { "Phone Throw",    Mode::echo,     6, 50.0f, 900.0f, 3200.0f,  30.0f,  60.0f,  5.0f,  2.0f,  0.0f, false, false },
        { "Dub Delay",      Mode::echo,     8, 80.0f, 250.0f, 4500.0f,  20.0f, 100.0f,  5.0f,  0.0f,  0.0f, false, false },
        { "Cloud Wash",     Mode::cloud,    9, 75.0f, 150.0f, 12000.0f, 15.0f, 150.0f, 120.0f, 0.0f,  0.0f, false, false },
        { "Ad-lib Space",   Mode::plate,    6, 35.0f, 300.0f, 10000.0f, 55.0f, 110.0f,  0.0f, -6.0f,  0.0f, false, true  },
    };
    return presets;
}

juce::AudioProcessorValueTreeState::ParameterLayout ThrowzProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    using A = juce::AudioParameterFloatAttributes;
    auto pct = A().withStringFromValueFunction ([] (float v, int) { return juce::String (juce::roundToInt (v)) + " %"; }).withLabel ("%");
    auto hz = A().withStringFromValueFunction ([] (float v, int) { return v >= 1000.0f ? juce::String (v / 1000.0f, 1) + " kHz" : juce::String (juce::roundToInt (v)) + " Hz"; });
    auto logR = [] (float lo, float hi)
    {
        return juce::NormalisableRange<float> (lo, hi, [] (float s, float e, float t) { return s * std::pow (e / s, t); },
                                               [] (float s, float e, float v) { return std::log (v / s) / std::log (e / s); });
    };
    const auto& p0 = factoryPresets().front();

    l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "throw", 1 }, "Throw", false));
    l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "mode", 1 }, "Mode", modeNames, (int) p0.mode));
    l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "division", 1 }, "Time", divisionNames(), p0.division));
    l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "length", 1 }, "Length", juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), p0.length, pct));
    l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "lowcut", 1 }, "Low Cut", logR (20.0f, 2000.0f), p0.lowCut, hz));
    l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "highcut", 1 }, "High Cut", logR (1000.0f, 20000.0f), p0.highCut, hz));
    l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "duck", 1 }, "Duck", juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), p0.duck, pct));
    l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "width", 1 }, "Width", juce::NormalisableRange<float> (0.0f, 150.0f, 0.1f), p0.width, pct));
    l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "swell", 1 }, "Swell", juce::NormalisableRange<float> (0.0f, 500.0f, 0.1f, 0.5f), p0.swell,
              A().withStringFromValueFunction ([] (float v, int) { return juce::String (juce::roundToInt (v)) + " ms"; }).withLabel ("ms")));
    l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "level", 1 }, "Level", juce::NormalisableRange<float> (-24.0f, 6.0f, 0.1f), p0.level,
              A().withStringFromValueFunction ([] (float v, int) { return (v > 0.05f ? "+" : "") + juce::String (v, 1) + " dB"; }).withLabel ("dB")));
    l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "drycut", 1 }, "Dry Cut", juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), p0.dryCut, pct));
    l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "reverse", 1 }, "Reverse", p0.reverse));
    l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "hold", 1 }, "Hold", false));
    l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "kill", 1 }, "Kill", false));
    l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "always", 1 }, "Always On", p0.always));
    l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "latch", 1 }, "Latch", false));
    return l;
}

ThrowzProcessor::ThrowzProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      state (*this, nullptr, "THROWZ", createLayout())
{
    auto raw = [this] (const char* id) { return state.getRawParameterValue (id); };
    throwP = raw ("throw"); latchP = raw ("latch"); alwaysP = raw ("always"); modeP = raw ("mode"); reverseP = raw ("reverse");
    holdP = raw ("hold"); killP = raw ("kill"); divisionP = raw ("division"); lengthP = raw ("length"); lowCutP = raw ("lowcut");
    highCutP = raw ("highcut"); duckP = raw ("duck"); widthP = raw ("width"); swellP = raw ("swell"); levelP = raw ("level");
    dryCutP = raw ("drycut");
    echo.setPlayHead (&echoHead);
    verb.setPlayHead (&verbHead);
    presetIndex = 0;
}

void ThrowzProcessor::loadPreset (int index)
{
    if (! juce::isPositiveAndBelow (index, getNumPresets()))
        return;
    presetIndex = index;
    forEachPresetValue (factoryPresets()[(size_t) index], [this] (const char* id, float v)
    {
        if (auto* p = state.getParameter (id))
            p->setValueNotifyingHost (p->convertTo0to1 (v));
    });
}

bool ThrowzProcessor::isModifiedFromPreset() const
{
    const int index = presetIndex.load();
    if (! juce::isPositiveAndBelow (index, getNumPresets()))
        return false;
    bool modified = false;
    forEachPresetValue (factoryPresets()[(size_t) index], [&] (const char* id, float v)
    {
        if (std::abs (state.getRawParameterValue (id)->load() - v) > 0.01f * juce::jmax (1.0f, std::abs (v)))
            modified = true;
    });
    return modified;
}

const juce::String ThrowzProcessor::getProgramName (int index)
{
    return juce::isPositiveAndBelow (index, getNumPresets()) ? factoryPresets()[(size_t) index].name : juce::String();
}

void ThrowzProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    sr = sampleRate;
    maxBlock = juce::jmax (16, samplesPerBlock);
    for (auto* p : { (juce::AudioProcessor*) &echo, (juce::AudioProcessor*) &verb })
    {
        p->setPlayConfigDetails (2, 2, sr, maxBlock);
        p->prepareToPlay (sr, maxBlock);
    }
    sendBuf.setSize (2, maxBlock);
    echoBuf.setSize (2, maxBlock);
    verbBuf.setSize (2, maxBlock);
    ctrlBuf.setSize (2, maxBlock);

    int size = 1;
    while (size < (int) (maxReverseSeconds * sr) + 16) size <<= 1;
    for (auto& r : revRing) r.assign ((size_t) size, 0.0f);
    revMask = size - 1;
    revPos = 0;
    hopCounter = 0;
    for (auto& g : grains) g = {};

    for (auto& ch : filters) for (auto& f : ch) f.reset();
    sendEnv = throwEnv = duckEnv = 0.0f;
    killGain = 1.0f;
    gateGain = 0.0f;
    reverseMix = reverseP->load() > 0.5f ? 1.0f : 0.0f;
    idleSamples = 1 << 30;
    wasKilled = killLatched = false;
    levelGain.reset (sr, 0.05);
    levelGain.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (levelP->load()));
    lowCutHz.reset (sr, 0.05);
    lowCutHz.setCurrentAndTargetValue (lowCutP->load());
    highCutHz.reset (sr, 0.05);
    highCutHz.setCurrentAndTargetValue (highCutP->load());
}

bool ThrowzProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto& out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;
    return layouts.getMainInputChannelSet() == out;
}

void ThrowzProcessor::configureEngines (Mode mode, float len, bool hold, bool killed, bool clearVerb) noexcept
{
    auto set = [] (juce::AudioProcessorValueTreeState& s, const char* id, float v)
    {
        if (auto* p = s.getRawParameterValue (id))
            p->store (v);
    };
    auto& e = echo.getState();
    auto& v = verb.getState();

    // Écho (Ekoz) : Amount 100 %, au tempo, tête 1, ducking interne coupé (celui de Throwz agit sur tout le retour).
    set (e, "amount", 100.0f); set (e, "sync", 1.0f); set (e, "heads", 0.0f); set (e, "tone", 50.0f);
    set (e, "duck", 0.0f); set (e, "output", 0.0f);
    set (e, "division", divisionP->load());
    const bool ping = mode == Mode::ping;
    set (e, "engine", ping ? 2.0f : 0.0f);       // Ping : Digital ; sinon Tape
    set (e, "stereo", ping || mode == Mode::echoVerb ? 2.0f : 1.0f);
    set (e, "age", ping ? 5.0f : 25.0f);
    const float repeats = killed ? 0.0f : hold ? 100.0f : len * (mode == Mode::echoVerb ? 0.8f : 0.92f);
    set (e, "repeats", repeats);

    // Réverbe (Reflekt) : époque Now, Amount 100 %. Length parcourt une plage de déclin propre au mode.
    set (v, "amount", 100.0f); set (v, "era", 2.0f); set (v, "width", 100.0f); set (v, "tone", 50.0f);
    set (v, "bass", 1.0f); set (v, "damping", 0.55f);
    set (v, "freeze", hold && ! killed ? 1.0f : 0.0f);
    const float t = len * 0.01f;
    float space = 0.0f, decay = 1.5f, pre = 15.0f, size = 55.0f, mod = 25.0f;
    switch (mode)
    {
        case Mode::plate:    space = 0.0f; decay = 0.6f * std::pow (5.0f / 0.6f, t); pre = 15.0f; size = 55.0f; mod = 25.0f; break;
        case Mode::hall:     space = 1.0f; decay = 1.2f * std::pow (9.0f / 1.2f, t); pre = 30.0f; size = 75.0f; mod = 30.0f; break;
        case Mode::cloud:    space = 3.0f; decay = 3.0f * std::pow (20.0f / 3.0f, t); pre = 45.0f; size = 90.0f; mod = 70.0f; break;
        case Mode::echoVerb: space = 0.0f; decay = 1.2f + 2.4f * t; pre = 10.0f; size = 60.0f; mod = 25.0f; break;
        case Mode::echo:
        case Mode::ping:     break;
    }
    // Changer d'espace vide le réseau de Reflekt : KILL s'en sert (un bloc sur un autre espace, puis retour).
    set (v, "space", clearVerb ? std::fmod (space + 1.0f, 4.0f) : space);
    set (v, "decay", decay); set (v, "predelay", pre); set (v, "size", size); set (v, "modulation", mod);
}

void ThrowzProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int numChannels = juce::jmin (buffer.getNumChannels(), getTotalNumOutputChannels(), 2);
    const int n = buffer.getNumSamples();
    for (int ch = getTotalNumInputChannels(); ch < buffer.getNumChannels(); ++ch)
        buffer.clear (ch, 0, n);
    if (numChannels == 0 || n == 0 || revRing[0].empty())
        return;

    const auto transport = readTransport (getPlayHead());
    if (transport.bpm > 1.0)
        bpm = juce::jlimit (20.0, 400.0, transport.bpm);
    echoHead.bpm = verbHead.bpm = bpm.load();

    float* L = buffer.getWritePointer (0);
    float* R = numChannels > 1 ? buffer.getWritePointer (1) : nullptr;
    for (int start = 0; start < n; start += maxBlock)
        processChunk (L + start, R != nullptr ? R + start : nullptr, juce::jmin (maxBlock, n - start));
}

float ThrowzProcessor::reverseSample (int ch) noexcept
{
    float out = 0.0f;
    const auto& ring = revRing[(size_t) ch];
    for (const auto& g : grains)
        if (g.active)
        {
            const float env = 0.5f - 0.5f * std::cos (2.0f * pi * (float) g.pos / (float) g.length);
            out += env * ring[(size_t) ((g.start - g.pos) & revMask)];
        }
    return out;
}

void ThrowzProcessor::processChunk (float* L, float* R, int n) noexcept
{
    const auto mode = (Mode) juce::jlimit (0, 5, juce::roundToInt (modeP->load()));
    const bool throwOn = throwP->load() > 0.5f, always = alwaysP->load() > 0.5f;
    const bool hold = holdP->load() > 0.5f, kill = killP->load() > 0.5f;

    // KILL : coupe la traîne et la garde coupée jusqu'au prochain envoi.
    bool clearVerb = false;
    if (kill && ! wasKilled)
    {
        killLatched = true;
        clearVerb = true;
    }
    wasKilled = kill;
    if (! kill && killLatched && (throwOn || always))
        killLatched = false;
    const bool killed = kill || killLatched;
    configureEngines (mode, lengthP->load(), hold, killed, clearVerb);

    const float sendTarget = (throwOn || always) && ! killed && ! hold ? 1.0f : 0.0f;
    const float throwTarget = throwOn && ! killed ? 1.0f : 0.0f;
    const float sendUp = 1.0f / (juce::jmax (0.003f, swellP->load() * 0.001f) * (float) sr);
    const float sendDown = 1.0f / (0.012f * (float) sr);
    const float throwUp = 1.0f / (0.010f * (float) sr), throwDown = 1.0f / (0.040f * (float) sr);
    const float killStep = 1.0f / (0.010f * (float) sr);
    const float duckA = 1.0f - std::exp (-1.0f / (0.005f * (float) sr));
    const float duckR = 1.0f - std::exp (-1.0f / (0.250f * (float) sr));
    const float duck = duckP->load() * 0.01f;
    const float dryCut = dryCutP->load() * 0.01f;

    // 1. Envoi, sec, ducking.
    float* sL = sendBuf.getWritePointer (0), * sR = sendBuf.getWritePointer (1);
    float* dryG = ctrlBuf.getWritePointer (0), * wetG = ctrlBuf.getWritePointer (1);
    float inPk = 0.0f, sendMax = 0.0f;
    for (int i = 0; i < n; ++i)
    {
        const float l = L[i], r = R != nullptr ? R[i] : l;
        const float lvl = juce::jmax (std::abs (l), std::abs (r));
        inPk = juce::jmax (inPk, lvl);
        ramp (sendEnv, sendTarget, sendUp, sendDown);
        ramp (throwEnv, throwTarget, throwUp, throwDown);
        ramp (killGain, killed ? 0.0f : 1.0f, killStep, killStep);
        duckEnv += (lvl > duckEnv ? duckA : duckR) * (lvl - duckEnv);
        sendMax = juce::jmax (sendMax, sendEnv);
        sL[i] = l * sendEnv;
        sR[i] = r * sendEnv;
        dryG[i] = 1.0f - dryCut * throwEnv;
        wetG[i] = (1.0f - duck * 0.94f * juce::jmin (1.0f, duckEnv * 4.0f)) * killGain;
    }

    // 2. Moteurs : chacun rend sec + retour, on retire le sec.
    auto runEngine = [n] (juce::AudioProcessor& p, juce::AudioBuffer<float>& buf, const float* inL, const float* inR, juce::MidiBuffer& midi)
    {
        if (inL != nullptr)
        {
            buf.copyFrom (0, 0, inL, n);
            buf.copyFrom (1, 0, inR, n);
        }
        else
            buf.clear (0, n);
        juce::AudioBuffer<float> view (buf.getArrayOfWritePointers(), 2, n);
        p.processBlock (view, midi);
        if (inL != nullptr)
        {
            juce::FloatVectorOperations::subtract (buf.getWritePointer (0), inL, n);
            juce::FloatVectorOperations::subtract (buf.getWritePointer (1), inR, n);
        }
    };
    const bool echoIn = usesEcho (mode);
    runEngine (echo, echoBuf, echoIn ? sL : nullptr, echoIn ? sR : nullptr, noMidi);
    const float* verbInL = isReverbMode (mode) ? sL : mode == Mode::echoVerb ? echoBuf.getReadPointer (0) : nullptr;
    const float* verbInR = isReverbMode (mode) ? sR : mode == Mode::echoVerb ? echoBuf.getReadPointer (1) : nullptr;
    runEngine (verb, verbBuf, verbInL, verbInR, noMidi);

    // 3. Retour : mélange du mode, reverse, filtres, largeur, gains.
    const float* eL = echoBuf.getReadPointer (0), * eR = echoBuf.getReadPointer (1);
    const float* vL = verbBuf.getReadPointer (0), * vR = verbBuf.getReadPointer (1);
    const float echoAmt = mode == Mode::echo || mode == Mode::ping ? 1.0f : mode == Mode::echoVerb ? 0.75f : 0.0f;
    const float verbAmt = isReverbMode (mode) ? 1.0f : mode == Mode::echoVerb ? 0.9f : 0.0f;

    levelGain.setTargetValue (juce::Decibels::decibelsToGain (levelP->load()));
    lowCutHz.setTargetValue (lowCutP->load());
    highCutHz.setTargetValue (highCutP->load());
    const float lc = lowCutHz.skip (n), hc = juce::jmin (highCutHz.skip (n), 0.45f * (float) sr);
    const float gLow = std::tan (pi * lc / (float) sr), gHigh = std::tan (pi * hc / (float) sr);
    constexpr float k = 1.41421356f;
    const float width = widthP->load() * 0.01f;
    const float reverseTarget = reverseP->load() > 0.5f ? 1.0f : 0.0f;
    const float revStep = 1.0f / (0.02f * (float) sr);
    const double beats = ekz::divisions()[(size_t) juce::jlimit (0, (int) ekz::divisions().size() - 1, juce::roundToInt (divisionP->load()))].beats;
    double windowSeconds = beats * 60.0 / bpm.load();
    while (windowSeconds > maxReverseSeconds - 0.05)
        windowSeconds *= 0.5;
    const int window = juce::jmax (64, (int) (windowSeconds * sr));
    const int idleLimit = (int) (0.25 * sr);

    float rawPeak = 0.0f, outPeak = 0.0f;
    for (int i = 0; i < n; ++i)
    {
        float w[2] { echoAmt * eL[i] + verbAmt * vL[i], echoAmt * eR[i] + verbAmt * vR[i] };

        // Reverse : la traîne des dernières « Time » secondes, relue à l'envers (montée vers le temps suivant).
        revPos = (revPos + 1) & revMask;
        revRing[0][(size_t) revPos] = w[0];
        revRing[1][(size_t) revPos] = w[1];
        if (--hopCounter <= 0)
        {
            for (auto& g : grains)
                if (! g.active)
                {
                    g = { revPos, window, 0, true };
                    break;
                }
            hopCounter = window / 2;
        }
        ramp (reverseMix, reverseTarget, revStep, revStep);
        if (reverseMix > 0.0f)
            for (int c = 0; c < 2; ++c)
                w[c] += reverseMix * (reverseSample (c) - w[c]);
        for (auto& g : grains)
            if (g.active && ++g.pos >= g.length)
                g.active = false;

        for (int c = 0; c < 2; ++c)
        {
            float x = filters[(size_t) c][0].process (w[c], gLow, k, 1);
            w[c] = filters[(size_t) c][1].process (x, gHigh, k, 0);
        }
        const float m = 0.5f * (w[0] + w[1]), s = 0.5f * (w[0] - w[1]) * width;
        const float wl = m + s, wr = m - s;
        rawPeak = juce::jmax (rawPeak, juce::jmax (std::abs (wl), std::abs (wr)));

        // Porte de silence : hors envoi et traîne sous -70 dB depuis 250 ms, le retour est coupé (sec exact).
        const float gateTarget = sendEnv > 0.0f || idleSamples < idleLimit ? 1.0f : 0.0f;
        ramp (gateGain, gateTarget, 1.0f / (0.002f * (float) sr), 1.0f / (0.05f * (float) sr));
        const float g = levelGain.getNextValue() * wetG[i] * gateGain;
        if (g > 0.0f)
        {
            const float oL = g * wl, oR = g * wr;
            outPeak = juce::jmax (outPeak, juce::jmax (std::abs (oL), std::abs (oR)));
            if (R != nullptr)
            {
                L[i] = L[i] * dryG[i] + oL;
                R[i] = R[i] * dryG[i] + oR;
            }
            else
                L[i] = L[i] * dryG[i] + 0.5f * (oL + oR);
        }
        else
        {
            L[i] *= dryG[i];
            if (R != nullptr) R[i] *= dryG[i];
        }
    }

    if (sendMax > 0.0f || rawPeak > 3.0e-4f)   // -70 dB : le souffle de bande d'Ekoz reste en dessous
        idleSamples = 0;
    else if (idleSamples < (1 << 30))
        idleSamples += n;

    // Sécurité : une valeur non finie vide tout (moteurs compris au prochain bloc via KILL interne).
    bool finite = true;
    for (int i = 0; i < n && finite; ++i)
        finite = std::isfinite (L[i]) && (R == nullptr || std::isfinite (R[i]));
    if (! finite)
    {
        juce::FloatVectorOperations::clear (L, n);
        if (R != nullptr) juce::FloatVectorOperations::clear (R, n);
        for (auto& ch : filters) for (auto& f : ch) f.reset();
        for (auto& r : revRing) std::fill (r.begin(), r.end(), 0.0f);
        killLatched = true;
    }

    inPeak.store (juce::jmax (inPk, inPeak.load (std::memory_order_relaxed)), std::memory_order_relaxed);
    wetPeak.store (juce::jmax (outPeak, wetPeak.load (std::memory_order_relaxed)), std::memory_order_relaxed);
    sendLevel.store (sendEnv, std::memory_order_relaxed);
}

juce::AudioProcessorEditor* ThrowzProcessor::createEditor() { return new ThrowzEditor (*this); }

void ThrowzProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto copy = state.copyState();
    copy.setProperty ("preset", presetIndex.load(), nullptr);
    if (auto xml = copy.createXml())
        copyXmlToBinary (*xml, destData);
}

void ThrowzProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (state.state.getType()))
        {
            auto tree = juce::ValueTree::fromXml (*xml);
            presetIndex = juce::jlimit (0, getNumPresets() - 1, (int) tree.getProperty ("preset", 0));
            state.replaceState (tree);
        }

    for (auto* prm : getParameters())
        if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (prm))
            if (auto* v = state.getRawParameterValue (r->getParameterID()))
                if (std::abs (r->getValue() - r->convertTo0to1 (v->load())) > 1.0e-6f)
                    r->setValueNotifyingHost (r->convertTo0to1 (v->load()));
}
