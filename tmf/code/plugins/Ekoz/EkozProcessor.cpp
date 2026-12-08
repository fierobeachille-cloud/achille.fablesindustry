#include "EkozProcessor.h"
#include "EkozEditor.h"
#include "single/SingleProcessor.h"   // readTransport

using namespace ekz;

namespace
{
    constexpr double twoPi = 6.28318530717958647692;
    const juce::StringArray engineNames { "Tape", "BBD", "Digital", "Diffuse" };
    const juce::StringArray stereoNames { "Mono", "Wide", "Ping Pong" };

    juce::StringArray divisionNames()
    {
        juce::StringArray s;
        for (const auto& d : divisions()) s.add (d.name);
        return s;
    }

    juce::StringArray headNames()
    {
        juce::StringArray s;
        for (const auto& h : headSets()) s.add (h.name);
        return s;
    }

    juce::String pct (float v, int) { return juce::String (juce::roundToInt (v)) + " %"; }

    float wetLaw (float a) noexcept { return 0.7f * std::pow (juce::jlimit (0.0f, 1.0f, a), 0.85f); }
    float feedbackLaw (float repeats01, float a) noexcept { return repeats01 * 0.98f * (0.4f + 0.6f * juce::jlimit (0.0f, 1.0f, a)); }

    template <typename Fn>
    void forEachPresetValue (const Preset& p, Fn&& fn)
    {
        fn ("engine", (float) (int) p.engine);
        fn ("sync", p.sync ? 1.0f : 0.0f);
        fn ("division", (float) p.division);
        fn ("time", p.timeMs);
        fn ("repeats", p.repeats);
        fn ("age", p.age);
        fn ("heads", (float) p.heads);
        fn ("stereo", (float) p.stereo);
        fn ("tone", p.tone);
        fn ("duck", p.duck);
    }
}

const std::vector<Preset>& ekz::factoryPresets()
{
    static const std::vector<Preset> presets
    {
        { "Space Tape",     Engine::tape,    true,  3, 350.0f, 45.0f, 45.0f, 6, 1, 45.0f, 0.0f },
        { "Slapback 57",    Engine::tape,    false, 0, 110.0f, 12.0f, 35.0f, 0, 0, 55.0f, 0.0f },
        { "Dub Station",    Engine::tape,    true,  8, 350.0f, 72.0f, 60.0f, 0, 2, 40.0f, 0.0f },
        { "Bucket Brigade", Engine::bbd,     true,  3, 350.0f, 40.0f, 40.0f, 0, 1, 50.0f, 0.0f },
        { "Chorus Echo",    Engine::bbd,     true,  0, 350.0f, 22.0f, 75.0f, 0, 1, 55.0f, 0.0f },
        { "Clean Quarter",  Engine::digital, true,  6, 350.0f, 35.0f, 0.0f,  0, 1, 60.0f, 0.0f },
        { "Ping Pong 8D",   Engine::digital, true,  5, 350.0f, 45.0f, 10.0f, 0, 2, 55.0f, 30.0f },
        { "Cloud Echo",     Engine::diffuse, true,  6, 350.0f, 60.0f, 30.0f, 0, 1, 45.0f, 0.0f },
        { "Worn Cassette",  Engine::tape,    true,  3, 350.0f, 35.0f, 90.0f, 0, 1, 40.0f, 0.0f },
        { "Dotted Lead",    Engine::tape,    true,  5, 350.0f, 35.0f, 25.0f, 0, 1, 55.0f, 35.0f },
        { "Vocal Throw",    Engine::digital, true,  6, 350.0f, 25.0f, 15.0f, 0, 2, 50.0f, 60.0f },
    };
    return presets;
}

juce::AudioProcessorValueTreeState::ParameterLayout EkozProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    using A = juce::AudioParameterFloatAttributes;
    auto pctAttr = A().withStringFromValueFunction (pct).withLabel ("%");

    l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "amount", 1 }, "Amount", juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 50.0f, pctAttr));
    l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "sync", 1 }, "Sync", true));
    l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "division", 1 }, "Time (sync)", divisionNames(), 6));
    l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "time", 1 }, "Time (ms)",
              juce::NormalisableRange<float> (20.0f, 2000.0f, [] (float s, float e, float t) { return s * std::pow (e / s, t); },
                                                              [] (float s, float e, float v) { return std::log (v / s) / std::log (e / s); }),
              350.0f, A().withStringFromValueFunction ([] (float v, int) { return juce::String (juce::roundToInt (v)) + " ms"; }).withLabel ("ms")));
    l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "repeats", 1 }, "Repeats", juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 40.0f, pctAttr));
    l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "age", 1 }, "Age", juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 35.0f, pctAttr));
    l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "engine", 1 }, "Engine", engineNames, 0));
    l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "heads", 1 }, "Heads", headNames(), 0));
    l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "stereo", 1 }, "Stereo", stereoNames, 1));
    l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "tone", 1 }, "Tone", juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 50.0f,
              A().withStringFromValueFunction ([] (float v, int) { return v < 45.0f ? "Dark " + juce::String (juce::roundToInt ((50.0f - v) * 2.0f))
                                                                             : v > 55.0f ? "Bright " + juce::String (juce::roundToInt ((v - 50.0f) * 2.0f)) : juce::String ("Neutral"); })));
    l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "duck", 1 }, "Duck", juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 0.0f, pctAttr));
    l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "output", 1 }, "Echo Level", juce::NormalisableRange<float> (-12.0f, 12.0f, 0.1f), 0.0f,
              A().withStringFromValueFunction ([] (float v, int) { return (v > 0.04f ? "+" : "") + juce::String (v, 1) + " dB"; }).withLabel ("dB")));
    return l;
}

EkozProcessor::EkozProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      state (*this, nullptr, "EKOZ", createLayout())
{
    auto raw = [this] (const char* id) { return state.getRawParameterValue (id); };
    amountP = raw ("amount"); syncP = raw ("sync"); divisionP = raw ("division"); timeP = raw ("time");
    repeatsP = raw ("repeats"); ageP = raw ("age"); engineP = raw ("engine"); headsP = raw ("heads");
    stereoP = raw ("stereo"); toneP = raw ("tone"); duckP = raw ("duck"); outputP = raw ("output");
    loadPreset (0);
}

void EkozProcessor::loadPreset (int index)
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

bool EkozProcessor::isModifiedFromPreset() const
{
    const int index = presetIndex.load();
    if (! juce::isPositiveAndBelow (index, getNumPresets()))
        return false;
    bool modified = false;
    const bool sync = syncP->load() > 0.5f;
    forEachPresetValue (factoryPresets()[(size_t) index], [&] (const char* id, float v)
    {
        const juce::String s (id);
        if ((s == "time" && sync) || (s == "division" && ! sync))
            return;   // le réglage de temps inutilisé ne compte pas
        if (std::abs (state.getRawParameterValue (id)->load() - v) > 0.01f * juce::jmax (1.0f, std::abs (v)))
            modified = true;
    });
    return modified;
}

const juce::String EkozProcessor::getProgramName (int index)
{
    return juce::isPositiveAndBelow (index, getNumPresets()) ? factoryPresets()[(size_t) index].name : juce::String();
}

double EkozProcessor::getDelaySeconds() const noexcept
{
    double t;
    if (syncP->load() > 0.5f)
    {
        const auto& d = divisions()[(size_t) juce::jlimit (0, (int) divisions().size() - 1, juce::roundToInt (divisionP->load()))];
        t = d.beats * 60.0 / juce::jlimit (20.0, 400.0, bpm.load());
        while (t > maxTimeSeconds)
            t *= 0.5;   // reste sur la grille, jamais tronqué
    }
    else
        t = timeP->load() * 0.001;
    return juce::jlimit (0.01, maxTimeSeconds, t);
}

std::vector<Echo> EkozProcessor::predictEchoes (double window) const
{
    std::vector<Echo> echoes;
    const auto engine = (Engine) juce::roundToInt (engineP->load());
    const int mask = engine == Engine::tape ? headSets()[(size_t) juce::jlimit (0, 6, juce::roundToInt (headsP->load()))].mask : 1;
    const double T = getDelaySeconds();
    const float a = amountP->load() * 0.01f;
    const float fb = feedbackLaw (repeatsP->load() * 0.01f, a);
    const float age = ageP->load() * 0.01f;
    int n = 0, longest = 1;
    for (int k = 0; k < 3; ++k)
        if (mask & (1 << k)) { ++n; longest = k + 1; }
    const float w = wetLaw (a) / std::sqrt ((float) n) * juce::Decibels::decibelsToGain (outputP->load());
    const double L = T * longest;
    const float darken = 1.0f - 0.08f * age;
    for (int m = 0; m < 64; ++m)
    {
        const float level = w * std::pow (fb * darken, (float) m);
        if (level < 0.001f && m > 0)
            break;
        for (int k = 0; k < 3; ++k)
            if (mask & (1 << k))
            {
                const double t = (k + 1) * T + m * L;
                if (t <= window)
                    echoes.push_back ({ t, level });
            }
    }
    return echoes;
}

void EkozProcessor::prepareToPlay (double sampleRate, int)
{
    sr = sampleRate;
    const int needed = (int) std::ceil ((3.0 * maxTimeSeconds + 0.05) * sr) + 8;
    int size = 1;
    while (size < needed) size <<= 1;
    lineMask = size - 1;
    for (auto& l : line) l.assign ((size_t) size, 0.0f);
    writePos = 0;
    delaySmoothed = getDelaySeconds() * sr;
    fbState = {};
    lpA = {}; lpB = {}; hpState = {};
    for (int ch = 0; ch < 2; ++ch)
    {
        const double lens[4] { 0.0071, 0.0113, 0.0171, 0.0237 };
        for (int k = 0; k < 4; ++k)
        {
            diffusers[(size_t) ch][(size_t) k].buf.assign ((size_t) juce::jmax (1, (int) (lens[k] * (1.0 + 0.07 * ch) * sr)), 0.0f);
            diffusers[(size_t) ch][(size_t) k].pos = 0;
        }
    }
    wowPhase = flutterPhase = 0.0;
    drift = driftTarget = 0.0f;
    duckEnv = 0.0f;
    const float a = amountP->load() * 0.01f;
    wetGain.reset (sr, 0.05);     wetGain.setCurrentAndTargetValue (wetLaw (a) * juce::Decibels::decibelsToGain (outputP->load()));
    feedbackGain.reset (sr, 0.08); feedbackGain.setCurrentAndTargetValue (feedbackLaw (repeatsP->load() * 0.01f, a));
    ageSmoothed.reset (sr, 0.1);   ageSmoothed.setCurrentAndTargetValue (ageP->load() * 0.01f);
}

bool EkozProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto& out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;
    return layouts.getMainInputChannelSet() == out;
}

float EkozProcessor::readLine (int ch, double delaySamples) const noexcept
{
    const auto& l = line[(size_t) ch];
    const double pos = (double) writePos - delaySamples;
    const double fl = std::floor (pos);
    const float t = (float) (pos - fl);
    const int i = (int) fl;
    const float y0 = l[(size_t) ((i - 1) & lineMask)], y1 = l[(size_t) (i & lineMask)];
    const float y2 = l[(size_t) ((i + 1) & lineMask)], y3 = l[(size_t) ((i + 2) & lineMask)];
    // Hermite (4 points).
    const float c1 = 0.5f * (y2 - y0);
    const float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
    const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
    return ((c3 * t + c2) * t + c1) * t + y1;
}

void EkozProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int numChannels = juce::jmin (buffer.getNumChannels(), getTotalNumOutputChannels(), 2);
    const int n = buffer.getNumSamples();
    for (int ch = getTotalNumInputChannels(); ch < buffer.getNumChannels(); ++ch)
        buffer.clear (ch, 0, n);
    if (numChannels == 0 || n == 0 || line[0].empty())
        return;

    const auto transport = readTransport (getPlayHead());
    if (transport.bpm > 1.0)
        bpm = juce::jlimit (20.0, 400.0, transport.bpm);

    const auto engine = (Engine) juce::jlimit (0, 3, juce::roundToInt (engineP->load()));
    const int mask = engine == Engine::tape ? headSets()[(size_t) juce::jlimit (0, 6, juce::roundToInt (headsP->load()))].mask : 1;
    int numHeads = 0, longest = 1;
    for (int k = 0; k < 3; ++k)
        if (mask & (1 << k)) { ++numHeads; longest = k + 1; }
    const float headNorm = 1.0f / std::sqrt ((float) numHeads);
    const int stereo = numChannels < 2 ? 0 : juce::jlimit (0, 2, juce::roundToInt (stereoP->load()));

    const float a = amountP->load() * 0.01f;
    wetGain.setTargetValue (wetLaw (a) * juce::Decibels::decibelsToGain (outputP->load()));
    feedbackGain.setTargetValue (feedbackLaw (repeatsP->load() * 0.01f, a));
    ageSmoothed.setTargetValue (ageP->load() * 0.01f);
    const float duck = duckP->load() * 0.01f;
    const double T = getDelaySeconds();
    const double target = T * sr;

    // Filtres de la boucle (calculés une fois par bloc).
    const float age = ageSmoothed.getCurrentValue();
    const float toneFactor = std::pow (2.0f, (toneP->load() * 0.01f - 0.5f) * 2.4f);
    float lpHz, hpHz, drive, glideTau, wowMs, flutterMs, driftMs, hissDb;
    switch (engine)
    {
        case Engine::tape:    lpHz = 15000.0f * std::pow (2.0f, -age * 2.1f); hpHz = 40.0f + 160.0f * age; drive = 0.6f + 2.2f * age;
                              glideTau = 0.25f; wowMs = 3.2f; flutterMs = 0.13f; driftMs = 1.4f; hissDb = -88.0f + 30.0f * age; break;
        case Engine::bbd:     lpHz = (float) juce::jlimit (2200.0, 9000.0, 9000.0 * std::sqrt (0.25 / T)) * std::pow (2.0f, -age * 0.8f);
                              hpHz = 50.0f + 100.0f * age; drive = 1.0f + 1.5f * age; glideTau = 0.15f; wowMs = 0.6f; flutterMs = 0.0f;
                              driftMs = 0.2f; hissDb = -92.0f + 28.0f * age; break;
        case Engine::digital: lpHz = 19000.0f * std::pow (2.0f, -age * 1.2f); hpHz = 20.0f + 80.0f * age; drive = 0.3f + 0.6f * age;
                              glideTau = 0.06f; wowMs = 0.0f; flutterMs = 0.0f; driftMs = 0.15f; hissDb = -200.0f; break;
        default:              lpHz = 12000.0f * std::pow (2.0f, -age * 1.6f); hpHz = 40.0f + 120.0f * age; drive = 0.8f + age;
                              glideTau = 0.2f; wowMs = 1.0f; flutterMs = 0.05f; driftMs = 0.6f; hissDb = -200.0f; break;
    }
    lpHz = juce::jlimit (300.0f, (float) (0.45 * sr), lpHz * toneFactor);
    const float lpCoef = 1.0f - std::exp (-(float) twoPi * lpHz / (float) sr);
    const float hpCoef = 1.0f - std::exp (-(float) twoPi * hpHz / (float) sr);
    const double glide = 1.0 - std::exp (-1.0 / (glideTau * sr));
    const float hissGain = juce::Decibels::decibelsToGain (hissDb, -199.0f);
    const float envA = 1.0f - std::exp (-1.0f / (0.005f * (float) sr)), envR = 1.0f - std::exp (-1.0f / (0.25f * (float) sr));
    const double spread = stereo == 1 ? 0.011 * sr : 0.0;

    float* L = buffer.getWritePointer (0);
    float* R = numChannels > 1 ? buffer.getWritePointer (1) : nullptr;
    float peak = 0.0f;

    auto shape = [this, lpCoef, hpCoef, drive, engine] (float x, int ch) noexcept
    {
        x -= hpState[(size_t) ch].lp (x, hpCoef);                              // grave qui s'amincit
        x = lpB[(size_t) ch].lp (lpA[(size_t) ch].lp (x, lpCoef), lpCoef);      // aigu qui s'use (12 dB/oct)
        if (engine == Engine::diffuse)
            for (auto& ap : diffusers[(size_t) ch])
                x = ap.process (x, 0.62f);
        return std::tanh (drive * x) / drive;                                   // saturation douce, jamais d'emballement
    };

    for (int i = 0; i < n; ++i)
    {
        delaySmoothed += (target - delaySmoothed) * glide;
        const float ag = ageSmoothed.getNextValue();
        const float w = wetGain.getNextValue();
        const float fb = feedbackGain.getNextValue();

        // Usure de la mécanique : wow, flutter, dérive lente aléatoire.
        wowPhase += 0.55 / sr;  if (wowPhase >= 1.0) wowPhase -= 1.0;
        flutterPhase += 6.3 / sr; if (flutterPhase >= 1.0) flutterPhase -= 1.0;
        if (--driftCounter <= 0) { driftTarget = random.nextFloat() * 2.0f - 1.0f; driftCounter = (int) (0.35 * sr); }
        drift += (driftTarget - drift) * (float) (1.0 / (0.3 * sr));
        const double wowS = std::sin (twoPi * wowPhase), flutS = std::sin (twoPi * flutterPhase);
        const double modBase = ag * 0.001 * sr;
        const double modL = modBase * (wowMs * wowS + flutterMs * flutS + driftMs * drift);
        const double modR = stereo == 1 ? modBase * (wowMs * std::cos (twoPi * wowPhase) + flutterMs * flutS + driftMs * drift) : modL;

        const float l = L[i], r = R != nullptr ? R[i] : l;
        const float lvl = std::max (std::abs (l), std::abs (r));
        duckEnv += (lvl > duckEnv ? envA : envR) * (lvl - duckEnv);
        const float duckGain = 1.0f - duck * 0.9f * juce::jmin (1.0f, duckEnv * 3.0f);

        float echo[2] {}, fbTap[2] {};
        const int lines = R != nullptr ? 2 : 1;
        for (int ch = 0; ch < lines; ++ch)
        {
            const double mod = ch == 0 ? modL : modR;
            for (int k = 0; k < 3; ++k)
                if (mask & (1 << k))
                {
                    const double d = juce::jlimit (4.0, (double) lineMask - 4.0, delaySmoothed * (k + 1) + mod + 2.0 + (ch == 1 ? spread : 0.0));
                    const float tap = readLine (ch, d);
                    echo[ch] += tap * headNorm;
                    if (k + 1 == longest) fbTap[ch] = tap;
                }
        }

        // Écriture sur la bande / dans la puce.
        const float mono = 0.5f * (l + r);
        float wl, wr;
        if (lines == 1)        { wl = l + fb * fbTap[0]; wr = 0.0f; }
        else if (stereo == 0)  { wl = mono + fb * fbTap[0]; wr = mono + fb * fbTap[1]; }
        else if (stereo == 1)  { wl = l + fb * fbTap[0]; wr = r + fb * fbTap[1]; }
        else                   { wl = mono + fb * fbTap[1]; wr = fb * fbTap[0]; }   // Ping Pong : croisé
        line[0][(size_t) writePos] = shape (wl, 0);
        if (lines > 1)
            line[1][(size_t) writePos] = shape (wr, 1);
        writePos = (writePos + 1) & lineMask;

        if (w > 0.0f)
        {
            const float g = w * duckGain;
            const float hiss = hissGain > 0.0f ? hissGain * (random.nextFloat() * 2.0f - 1.0f) : 0.0f;
            const float eL = g * (echo[0] + hiss);
            L[i] = l + eL;
            peak = std::max (peak, std::abs (eL));
            if (R != nullptr)
            {
                const float eR = g * ((lines > 1 ? echo[1] : echo[0]) + hiss);
                R[i] = r + eR;
                peak = std::max (peak, std::abs (eR));
            }
        }
    }

    // Garde-fou.
    for (int ch = 0; ch < numChannels; ++ch)
        for (int i = 0; i < n; ++i)
            if (! std::isfinite (buffer.getSample (ch, i)))
            {
                for (auto& l : line) std::fill (l.begin(), l.end(), 0.0f);
                lpA = {}; lpB = {}; hpState = {};
                buffer.clear();
                return;
            }

    wetPeak.store (std::max (peak, wetPeak.load (std::memory_order_relaxed)), std::memory_order_relaxed);
}

juce::AudioProcessorEditor* EkozProcessor::createEditor() { return new EkozEditor (*this); }

void EkozProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto copy = state.copyState();
    copy.setProperty ("preset", presetIndex.load(), nullptr);
    if (auto xml = copy.createXml())
        copyXmlToBinary (*xml, destData);
}

void EkozProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (state.state.getType()))
        {
            auto tree = juce::ValueTree::fromXml (*xml);
            presetIndex = juce::jlimit (0, getNumPresets() - 1, (int) tree.getProperty ("preset", 0));
            state.replaceState (tree);
        }

    // Réaligne chaque paramètre sur la valeur restaurée (sinon un booléen tenu à une valeur intermédiaire, ex. 0,4,
    // ne bouge pas : l'APVTS le croit déjà à 0).
    for (auto* prm : getParameters())
        if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (prm))
            if (auto* v = state.getRawParameterValue (r->getParameterID()))
                if (std::abs (r->getValue() - r->convertTo0to1 (v->load())) > 1.0e-6f)
                    r->setValueNotifyingHost (r->convertTo0to1 (v->load()));
}
