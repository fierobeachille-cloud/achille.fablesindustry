#include "ReflektProcessor.h"
#include "ReflektEditor.h"

using namespace rfk;

namespace
{
    constexpr float twoPi = 6.28318530717958647692f;
    const juce::StringArray spaceNames { "Plate", "Hall", "Room", "Cloud" };
    const juce::StringArray eraNames { "1978", "1986", "Now" };

    // Longueurs du réseau (ms, nombres premiers entre eux à l'échelle de l'échantillon).
    constexpr std::array<float, 8> fdnMs { 29.7f, 37.1f, 41.1f, 43.7f, 53.1f, 59.3f, 67.9f, 73.3f };
    constexpr std::array<float, 8> outL { 1, 1, -1, -1, 1, -1, 1, -1 };
    constexpr std::array<float, 8> outR { 1, -1, 1, -1, -1, 1, 1, -1 };
    constexpr std::array<float, 8> inSign { 1, -1, 1, 1, -1, 1, -1, -1 };
    constexpr float maxFdnScale = 1.9f;

    // Plaque de Dattorro : longueurs à 29 761 Hz.
    constexpr double plateRate = 29761.0;
    constexpr float plateLoop = 21589.0f / 29761.0f;   // tour complet du réservoir (s), à l'échelle 1

    float wetLaw (float a) noexcept { return 0.8f * std::pow (juce::jlimit (0.0f, 1.0f, a), 0.85f); }
    float decayLaw (float decay, float a) noexcept { return decay * (0.35f + 0.65f * juce::jlimit (0.0f, 1.0f, a)); }
    float sizeLaw (float size01, float a) noexcept { return size01 * (0.55f + 0.45f * juce::jlimit (0.0f, 1.0f, a)); }

    float fdnScaleFor (Space s, float size) noexcept
    {
        switch (s)
        {
            case Space::room:  return 0.2f + 0.35f * size;
            case Space::cloud: return 0.9f + 0.9f * size;
            default:           return 0.6f + 1.0f * size;
        }
    }

    template <typename Fn>
    void forEachPresetValue (const Preset& p, Fn&& fn)
    {
        fn ("space", (float) (int) p.space);
        fn ("era", (float) (int) p.era);
        fn ("decay", p.decay);
        fn ("predelay", p.predelay);
        fn ("size", p.size);
        fn ("tone", p.tone);
        fn ("bass", p.bass);
        fn ("damping", p.damping);
        fn ("width", p.width);
        fn ("modulation", p.modulation);
    }
}

const std::vector<Preset>& rfk::factoryPresets()
{
    static const std::vector<Preset> presets
    {
        { "EMT Plate 78", Space::plate, Era::y1978, 2.2f, 10.0f, 70.0f, 55.0f, 1.0f, 0.55f, 100.0f, 20.0f },
        { "Vocal Plate",  Space::plate, Era::now,   1.6f, 30.0f, 60.0f, 60.0f, 0.9f, 0.60f, 110.0f, 25.0f },
        { "Hall 86",      Space::hall,  Era::y1986, 3.2f, 25.0f, 70.0f, 50.0f, 1.1f, 0.45f, 110.0f, 45.0f },
        { "Big Hall",     Space::hall,  Era::now,   4.5f, 35.0f, 85.0f, 50.0f, 1.2f, 0.50f, 120.0f, 30.0f },
        { "Small Room",   Space::room,  Era::now,   0.7f, 5.0f,  40.0f, 55.0f, 1.0f, 0.60f, 90.0f,  15.0f },
        { "Drum Room 78", Space::room,  Era::y1978, 0.9f, 8.0f,  55.0f, 50.0f, 1.1f, 0.50f, 100.0f, 10.0f },
        { "Cathedral",    Space::hall,  Era::now,   9.0f, 45.0f, 100.0f, 45.0f, 1.3f, 0.40f, 130.0f, 25.0f },
        { "Cloud",        Space::cloud, Era::now,   12.0f, 60.0f, 90.0f, 50.0f, 1.0f, 0.55f, 140.0f, 80.0f },
        { "Dark Chamber", Space::room,  Era::y1986, 1.6f, 15.0f, 65.0f, 30.0f, 1.2f, 0.35f, 100.0f, 30.0f },
        { "Snare Plate",  Space::plate, Era::y1978, 1.2f, 0.0f,  50.0f, 62.0f, 0.8f, 0.60f, 100.0f, 15.0f },
        { "Ambient 86",   Space::cloud, Era::y1986, 6.0f, 40.0f, 80.0f, 45.0f, 1.0f, 0.50f, 130.0f, 60.0f },
    };
    return presets;
}

juce::AudioProcessorValueTreeState::ParameterLayout ReflektProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    using A = juce::AudioParameterFloatAttributes;
    auto pct = A().withStringFromValueFunction ([] (float v, int) { return juce::String (juce::roundToInt (v)) + " %"; }).withLabel ("%");
    auto logR = [] (float lo, float hi)
    {
        return juce::NormalisableRange<float> (lo, hi, [] (float s, float e, float t) { return s * std::pow (e / s, t); },
                                               [] (float s, float e, float v) { return std::log (v / s) / std::log (e / s); });
    };

    l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "amount", 1 }, "Amount", juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 40.0f, pct));
    l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "space", 1 }, "Space", spaceNames, 1));
    l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "era", 1 }, "Era", eraNames, 2));
    l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "decay", 1 }, "Decay", logR (0.2f, 20.0f), 2.4f,
              A().withStringFromValueFunction ([] (float v, int) { return juce::String (v, v < 10.0f ? 2 : 1) + " s"; }).withLabel ("s")));
    l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "predelay", 1 }, "Pre-delay", juce::NormalisableRange<float> (0.0f, 250.0f, 0.1f, 0.5f), 20.0f,
              A().withStringFromValueFunction ([] (float v, int) { return juce::String (juce::roundToInt (v)) + " ms"; }).withLabel ("ms")));
    l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "size", 1 }, "Size", juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 60.0f, pct));
    l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "tone", 1 }, "Tone", juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 50.0f,
              A().withStringFromValueFunction ([] (float v, int) { return v < 45.0f ? "Dark " + juce::String (juce::roundToInt ((50.0f - v) * 2.0f))
                                                                             : v > 55.0f ? "Bright " + juce::String (juce::roundToInt ((v - 50.0f) * 2.0f)) : juce::String ("Neutral"); })));
    l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "bass", 1 }, "Low Decay", juce::NormalisableRange<float> (0.5f, 2.0f, 0.01f), 1.0f,
              A().withStringFromValueFunction ([] (float v, int) { return "x" + juce::String (v, 2); })));
    l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "damping", 1 }, "High Decay", juce::NormalisableRange<float> (0.1f, 1.0f, 0.01f), 0.5f,
              A().withStringFromValueFunction ([] (float v, int) { return "x" + juce::String (v, 2); })));
    l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "width", 1 }, "Width", juce::NormalisableRange<float> (0.0f, 150.0f, 0.1f), 100.0f, pct));
    l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "modulation", 1 }, "Modulation", juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 30.0f, pct));
    l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "freeze", 1 }, "Freeze", false));
    return l;
}

ReflektProcessor::ReflektProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      state (*this, nullptr, "REFLEKT", createLayout())
{
    auto raw = [this] (const char* id) { return state.getRawParameterValue (id); };
    amountP = raw ("amount"); spaceP = raw ("space"); eraP = raw ("era"); decayP = raw ("decay"); predelayP = raw ("predelay");
    sizeP = raw ("size"); toneP = raw ("tone"); bassP = raw ("bass"); dampingP = raw ("damping"); widthP = raw ("width");
    modP = raw ("modulation"); freezeP = raw ("freeze");
    loadPreset (2);
}

void ReflektProcessor::loadPreset (int index)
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

bool ReflektProcessor::isModifiedFromPreset() const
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

const juce::String ReflektProcessor::getProgramName (int index)
{
    return juce::isPositiveAndBelow (index, getNumPresets()) ? factoryPresets()[(size_t) index].name : juce::String();
}

ReflektProcessor::Shape ReflektProcessor::getShape() const
{
    const float a = amountP->load() * 0.01f;
    const float t = decayLaw (decayP->load(), a);
    return { t * bassP->load(), t, t * dampingP->load(), predelayP->load() * 0.001f, wetLaw (a) };
}

void ReflektProcessor::prepareToPlay (double sampleRate, int)
{
    sr = sampleRate;
    predelay.prepare ((int) (0.26 * sr) + 8);
    for (auto& d : inputDiffusers)
        d.line.prepare ((int) (0.02 * 1.6 * sr) + 8);
    for (int i = 0; i < fdnSize; ++i)
    {
        lines[(size_t) i].prepare ((int) (fdnMs[(size_t) i] * 0.001f * maxFdnScale * (float) sr) + 256);
        baseLen[(size_t) i] = fdnMs[(size_t) i] * 0.001f * (float) sr;
        bands[(size_t) i] = {};
        modValue[(size_t) i] = modTarget[(size_t) i] = 0.0f;
        modCounter[(size_t) i] = 0;
    }
    aLow = 1.0f - std::exp (-twoPi * 250.0f / (float) sr);
    aHigh = 1.0f - std::exp (-twoPi * 4000.0f / (float) sr);

    plateScale = sr / plateRate * 1.45;   // place pour Size au maximum
    auto len = [this] (int n) { return (int) (n * plateScale) + 64; };
    plateD1.prepare (len (4453)); plateD2.prepare (len (3720)); plateD3.prepare (len (4217)); plateD4.prepare (len (3163));
    plateAp1.line.prepare (len (672 + 32)); plateAp2.line.prepare (len (1800)); plateAp3.line.prepare (len (908 + 32)); plateAp4.line.prepare (len (2656));
    const int inLens[4] { 142, 107, 379, 277 };
    for (int k = 0; k < 4; ++k)
        plateIn[(size_t) k].line.prepare (len (inLens[k]));
    plateBw = plateDamp1 = plateDamp2 = plateFb = plateLowZ1 = plateLowZ2 = 0.0f;
    platePhase = 0.0;

    eraLp1 = {}; eraLp2 = {}; toneZ = {};
    const float a = amountP->load() * 0.01f;
    wetGain.reset (sr, 0.05);
    wetGain.setCurrentAndTargetValue (wetLaw (a));
    sizeSmoothed.reset (sr, 0.4);
    sizeSmoothed.setCurrentAndTargetValue (sizeLaw (sizeP->load() * 0.01f, a));
    lastT60 = -1.0f;
    lastSpace = -1;
}

bool ReflektProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto& out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;
    return layouts.getMainInputChannelSet() == out;
}

void ReflektProcessor::updateDecay (float t60, float bass, float damping, float sizeScale, bool freeze)
{
    for (int i = 0; i < fdnSize; ++i)
    {
        const float seconds = baseLen[(size_t) i] * sizeScale / (float) sr;
        auto g = [seconds] (float t) { return std::pow (10.0f, -3.0f * seconds / juce::jmax (0.05f, t)); };
        if (freeze)
        {
            gLow[(size_t) i] = gMid[(size_t) i] = gHigh[(size_t) i] = 0.99999f;
            continue;
        }
        gLow[(size_t) i] = juce::jmin (0.9995f, g (t60 * bass));
        gMid[(size_t) i] = juce::jmin (0.9995f, g (t60));
        gHigh[(size_t) i] = juce::jmin (0.9995f, g (t60 * damping));
    }
}

void ReflektProcessor::processFdn (float inL, float inR, float& oL, float& oR, float sizeScale, float modDepth, bool freeze) noexcept
{
    std::array<float, fdnSize> x {}, y {};
    float sum = 0.0f;
    for (int i = 0; i < fdnSize; ++i)
    {
        // Modulation aléatoire lissée (pas de sinus : pas de battement audible).
        if (--modCounter[(size_t) i] <= 0)
        {
            modTarget[(size_t) i] = random.nextFloat() * 2.0f - 1.0f;
            modCounter[(size_t) i] = (int) (sr * (0.15 + 0.25 * random.nextDouble()));
        }
        modValue[(size_t) i] += (modTarget[(size_t) i] - modValue[(size_t) i]) * (float) (1.0 / (0.25 * sr));
        const float d = juce::jlimit (2.0f, (float) lines[(size_t) i].mask - 4.0f, baseLen[(size_t) i] * sizeScale + modDepth * (1.0f + modValue[(size_t) i]));
        x[(size_t) i] = lines[(size_t) i].atFrac (d);
        y[(size_t) i] = bands[(size_t) i].process (x[(size_t) i], aLow, aHigh, gLow[(size_t) i], gMid[(size_t) i], gHigh[(size_t) i]);
        sum += y[(size_t) i];
    }
    const float h = sum * (2.0f / (float) fdnSize);   // Householder
    const float mono = 0.5f * (inL + inR), side = 0.5f * (inL - inR);
    oL = oR = 0.0f;
    for (int i = 0; i < fdnSize; ++i)
    {
        const float inj = freeze ? 0.0f : (mono * inSign[(size_t) i] + side * (i % 2 == 0 ? 0.5f : -0.5f)) * 0.35f;
        lines[(size_t) i].push (y[(size_t) i] - h + inj);
        oL += x[(size_t) i] * outL[(size_t) i];
        oR += x[(size_t) i] * outR[(size_t) i];
    }
    oL *= 0.35f;
    oR *= 0.35f;
}

void ReflektProcessor::processPlate (float in, float& oL, float& oR, float modDepth, bool freeze) noexcept
{
    const float s = (float) (plateScale / 1.45) * (0.7f + 0.6f * sizeSmoothed.getCurrentValue());
    auto L = [s] (int n) { return (float) n * s; };

    // Bande passante d'entrée et diffusion d'entrée.
    plateBw += 0.7f * ((freeze ? 0.0f : in) - plateBw);
    float x = plateBw;
    x = plateIn[0].process (x, L (142), 0.75f);
    x = plateIn[1].process (x, L (107), 0.75f);
    x = plateIn[2].process (x, L (379), 0.625f);
    x = plateIn[3].process (x, L (277), 0.625f);

    platePhase += 1.0 / sr;
    if (platePhase > 1.0e6) platePhase = 0.0;
    const float mod1 = modDepth * std::sin (twoPi * 0.9f * (float) platePhase);
    const float mod2 = modDepth * std::cos (twoPi * 0.73f * (float) platePhase);

    // Moitié gauche du réservoir.
    float a = x + plateDecay * plateFb;
    a = plateAp1.process (a, L (672) + mod1, -0.70f);
    plateD1.push (a);
    float b = plateD1.at ((int) L (4453));
    plateDamp1 += (1.0f - plateDampCoef) * (b - plateDamp1);
    float c = plateAp2.process (plateDamp1 * plateDecay, L (1800), 0.50f);
    plateD2.push (c);
    const float leftOut = plateD2.at ((int) L (3720));

    // Moitié droite.
    float d = x + plateDecay * leftOut;
    d = plateAp3.process (d, L (908) + mod2, -0.70f);
    plateD3.push (d);
    float e = plateD3.at ((int) L (4217));
    plateDamp2 += (1.0f - plateDampCoef) * (e - plateDamp2);
    float f = plateAp4.process (plateDamp2 * plateDecay, L (2656), 0.50f);
    plateD4.push (f);
    plateFb = plateD4.at ((int) L (3163));

    // Prises de sortie (Dattorro, tableau 2).
    auto t = [&L] (int n) { return (int) L (n); };
    oL = plateD1.at (t (266)) + plateD1.at (t (2974)) - plateAp2.line.at (t (1913)) + plateD2.at (t (1996))
       - plateD3.at (t (1990)) - plateAp4.line.at (t (187)) - plateD4.at (t (1066));
    oR = plateD3.at (t (353)) + plateD3.at (t (3627)) - plateAp4.line.at (t (1228)) + plateD4.at (t (2673))
       - plateD1.at (t (2111)) - plateAp2.line.at (t (335)) - plateD2.at (t (121));
    oL *= 0.6f;
    oR *= 0.6f;
}

void ReflektProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int numChannels = juce::jmin (buffer.getNumChannels(), getTotalNumOutputChannels(), 2);
    const int n = buffer.getNumSamples();
    for (int ch = getTotalNumInputChannels(); ch < buffer.getNumChannels(); ++ch)
        buffer.clear (ch, 0, n);
    if (numChannels == 0 || n == 0 || predelay.buf.empty())
        return;

    const float a = amountP->load() * 0.01f;
    const auto space = (Space) juce::jlimit (0, 3, juce::roundToInt (spaceP->load()));
    const auto era = (Era) juce::jlimit (0, 2, juce::roundToInt (eraP->load()));
    const bool freeze = freezeP->load() > 0.5f;
    wetGain.setTargetValue (wetLaw (a));
    sizeSmoothed.setTargetValue (sizeLaw (sizeP->load() * 0.01f, a));

    if ((int) space != lastSpace)
    {
        // Changement d'espace : on repart d'un réseau vide (la queue de l'autre espace s'arrête).
        for (auto& l : lines) l.clear();
        for (auto* l : { &plateD1, &plateD2, &plateD3, &plateD4 }) l->clear();
        for (auto* ap : { &plateAp1, &plateAp2, &plateAp3, &plateAp4 }) ap->line.clear();
        plateFb = plateDamp1 = plateDamp2 = 0.0f;
        lastSpace = (int) space;
    }

    const float t60 = decayLaw (decayP->load(), a);
    const float bass = bassP->load(), damping = dampingP->load();
    const float sizeNow = sizeSmoothed.getCurrentValue();
    const float fdnScale = fdnScaleFor (space, sizeNow);
    updateDecay (t60, bass, damping, fdnScale, freeze);

    // Plaque : déclin par demi-réservoir, amortissement de l'aigu.
    // Le déclin est appliqué deux fois par demi-réservoir : quatre fois par tour.
    const float plateLoopS = plateLoop * 0.25f * (0.7f + 0.6f * sizeNow);
    plateDecay = freeze ? 0.99999f : juce::jmin (0.9995f, std::pow (10.0f, -3.0f * plateLoopS / juce::jmax (0.05f, t60)));
    plateDampCoef = freeze ? 0.0f : juce::jlimit (0.0f, 0.85f, 0.75f * (1.0f - damping));

    // Époque : bande passante de sortie, profondeur de modulation, grain.
    const float eraHz = era == Era::y1978 ? 9000.0f : era == Era::y1986 ? 12500.0f : 20000.0f;
    eraCoef = eraHz >= 0.45f * (float) sr ? 1.0f : 1.0f - std::exp (-twoPi * eraHz / (float) sr);
    const float modMs = (era == Era::y1978 ? 0.3f : era == Era::y1986 ? 1.1f : 0.6f) * modP->load() * 0.01f * (space == Space::cloud ? 2.0f : 1.0f);
    const float modDepth = modMs * 0.001f * (float) sr;
    quantStep = era == Era::y1978 ? 1.0f / 2048.0f : era == Era::y1986 ? 1.0f / 8192.0f : 0.0f;
    const float tone = toneP->load() * 0.01f;
    const float darkHz = 20000.0f * std::pow (2.0f, -(0.5f - juce::jmin (0.5f, tone)) * 2.0f * 3.0f);
    const float darkCoef = darkHz >= 0.45f * (float) sr ? 1.0f : 1.0f - std::exp (-twoPi * darkHz / (float) sr);
    const float brightK = juce::jmax (0.0f, tone - 0.5f) * 1.6f;
    const float brightCoef = 1.0f - std::exp (-twoPi * 3000.0f / (float) sr);
    const float width = widthP->load() * 0.01f;
    const float preTarget = predelayP->load() * 0.001f * (float) sr;
    const float diffScale = space == Space::room ? 0.6f : space == Space::cloud ? 1.5f : 1.0f;
    const float diffG = space == Space::cloud ? 0.75f : 0.7f;
    static constexpr float diffMs[4] { 4.7f, 3.6f, 12.7f, 9.3f };

    float* L = buffer.getWritePointer (0);
    float* R = numChannels > 1 ? buffer.getWritePointer (1) : nullptr;
    float peak = 0.0f;

    for (int i = 0; i < n; ++i)
    {
        sizeSmoothed.getNextValue();
        const float w = wetGain.getNextValue();
        const float l = L[i], r = R != nullptr ? R[i] : l;

        predelay.push (0.5f * (l + r));
        const float pre = predelay.atFrac (juce::jlimit (0.0f, (float) predelay.mask - 2.0f, preTarget));
        const float preSide = 0.5f * (l - r);

        float wl, wr;
        if (space == Space::plate)
            processPlate (pre, wl, wr, modDepth * 0.5f, freeze);
        else
        {
            float x = pre;
            for (int k = 0; k < 4; ++k)
                x = inputDiffusers[(size_t) k].process (x, diffMs[k] * diffScale * 0.001f * (float) sr, diffG);
            processFdn (x + preSide * 0.5f, x - preSide * 0.5f, wl, wr, fdnScale, modDepth, freeze);
        }

        // Couleur : époque, tonalité, grain ; largeur.
        float wet[2] { wl, wr };
        for (int ch = 0; ch < 2; ++ch)
        {
            float v = wet[ch];
            eraLp1[(size_t) ch] += eraCoef * (v - eraLp1[(size_t) ch]);
            eraLp2[(size_t) ch] += eraCoef * (eraLp1[(size_t) ch] - eraLp2[(size_t) ch]);
            v = eraCoef < 1.0f ? eraLp2[(size_t) ch] : v;
            toneZ[(size_t) ch] += (tone < 0.5f ? darkCoef : brightCoef) * (v - toneZ[(size_t) ch]);
            v = tone < 0.5f ? toneZ[(size_t) ch] : v + brightK * (v - toneZ[(size_t) ch]);
            if (quantStep > 0.0f)
                v = quantStep * std::round (v / quantStep + (random.nextFloat() - random.nextFloat()) * 0.5f);
            wet[ch] = v;
        }
        const float m = 0.5f * (wet[0] + wet[1]), s = 0.5f * (wet[0] - wet[1]) * width;

        if (w > 0.0f)
        {
            const float eL = w * (m + s), eR = w * (m - s);
            L[i] = l + (R != nullptr ? eL : m * w);
            if (R != nullptr) R[i] = r + eR;
            peak = std::max (peak, std::max (std::abs (eL), std::abs (eR)));
        }
    }

    for (int ch = 0; ch < numChannels; ++ch)
        for (int i = 0; i < n; ++i)
            if (! std::isfinite (buffer.getSample (ch, i)))
            {
                lastSpace = -1;   // vide tout au prochain bloc
                for (auto& b : bands) b = {};
                buffer.clear();
                return;
            }

    wetPeak.store (std::max (peak, wetPeak.load (std::memory_order_relaxed)), std::memory_order_relaxed);
}

juce::AudioProcessorEditor* ReflektProcessor::createEditor() { return new ReflektEditor (*this); }

void ReflektProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto copy = state.copyState();
    copy.setProperty ("preset", presetIndex.load(), nullptr);
    if (auto xml = copy.createXml())
        copyXmlToBinary (*xml, destData);
}

void ReflektProcessor::setStateInformation (const void* data, int sizeInBytes)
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
