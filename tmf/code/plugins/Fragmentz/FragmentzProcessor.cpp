#include "FragmentzProcessor.h"
#include "FragmentzEditor.h"

using namespace frz;

namespace
{
    const juce::StringArray typeNames { "Bell", "Low Shelf", "High Shelf", "Low Cut", "High Cut", "Notch", "Band Pass", "Tilt" };
    const juce::StringArray slopeNames { "6 dB", "12 dB", "18 dB", "24 dB", "36 dB", "48 dB" };
    const juce::StringArray stereoNames { "Stereo", "Left", "Right", "Mid", "Side" };
    const juce::StringArray characterNames { "Clean", "Tube", "Console", "Tape" };

    constexpr std::array<float, numBands> defaultFreq { 30.0f, 80.0f, 200.0f, 500.0f, 1200.0f, 3000.0f, 7000.0f, 15000.0f };
    constexpr std::array<BandType, numBands> defaultType { BandType::lowCut, BandType::lowShelf, BandType::bell, BandType::bell,
                                                           BandType::bell, BandType::bell, BandType::highShelf, BandType::highCut };
    constexpr int subBlock = 32;

    juce::NormalisableRange<float> logRange (float lo, float hi)
    {
        return { lo, hi,
                 [] (float s, float e, float t) { return s * std::pow (e / s, t); },
                 [] (float s, float e, float v) { return std::log (v / s) / std::log (e / s); } };
    }

    juce::String freqText (float hz)
    {
        if (hz >= 1000.0f)
            return juce::String (hz / 1000.0f, hz >= 10000.0f ? 1 : 2) + " kHz";
        return juce::String (hz, hz < 100.0f ? 1 : 0) + " Hz";
    }

    juce::String dbText (float db) { return (db > 0.04f ? "+" : "") + juce::String (db, 1) + " dB"; }

    // Primitives (ADAA d'ordre 1) des saturations.
    inline double logCosh (double x) noexcept
    {
        const double a = std::abs (x);
        return a + std::log1p (std::exp (-2.0 * a)) - 0.69314718055994531;
    }

    constexpr double tubeBias = 0.25;
    const double tubeTanhBias = std::tanh (tubeBias);
    const double tubeNorm = 1.0 - tubeTanhBias * tubeTanhBias;   // pente à 0 = sech²(biais)
}

namespace frz
{
    const std::vector<Preset>& factoryPresets()
    {
        using B = Preset::Band;
        auto band = [] (BandType t, float f, float g, float q, int slope = 1, float dyn = 0.0f, float thr = -24.0f, int stereo = 0)
        {
            B b;
            b.type = t; b.freq = f; b.gain = g; b.q = q; b.slope = slope; b.dyn = dyn; b.thr = thr; b.stereo = stereo;
            return b;
        };

        static const std::vector<Preset> presets
        {
            { "Flat", {}, 0.0f, 0, 0.0f },
            { "Vocal Air", { { 0, band (BandType::lowCut, 90.0f, 0.0f, 0.71f, 2) },
                             { 2, band (BandType::bell, 320.0f, -2.0f, 1.0f) },
                             { 4, band (BandType::bell, 3000.0f, 1.5f, 0.8f) },
                             { 5, band (BandType::bell, 6500.0f, 0.0f, 3.0f, 1, -5.0f, -32.0f) },
                             { 6, band (BandType::highShelf, 10000.0f, 3.5f, 0.71f) } }, 0.0f, 0, 0.0f },
            { "Kick Punch", { { 0, band (BandType::lowCut, 28.0f, 0.0f, 0.71f, 3) },
                              { 2, band (BandType::bell, 60.0f, 3.0f, 1.2f) },
                              { 3, band (BandType::bell, 350.0f, -4.0f, 1.5f) },
                              { 5, band (BandType::bell, 3500.0f, 3.0f, 1.0f) } }, 0.0f, 0, 0.0f },
            { "Bass Tight", { { 0, band (BandType::lowCut, 35.0f, 0.0f, 0.71f, 3) },
                              { 1, band (BandType::lowShelf, 90.0f, 2.0f, 0.71f) },
                              { 3, band (BandType::bell, 250.0f, -2.0f, 1.2f, 1, -4.0f, -26.0f) },
                              { 4, band (BandType::bell, 900.0f, 1.5f, 1.0f) },
                              { 7, band (BandType::highCut, 9000.0f, 0.0f, 0.71f, 1) } }, 10.0f, 1, 0.0f },
            { "Snare Crack", { { 0, band (BandType::lowCut, 80.0f, 0.0f, 0.71f, 1) },
                               { 2, band (BandType::bell, 200.0f, 2.0f, 1.2f) },
                               { 3, band (BandType::bell, 800.0f, -3.0f, 2.0f) },
                               { 5, band (BandType::bell, 5000.0f, 3.0f, 1.0f) },
                               { 6, band (BandType::highShelf, 12000.0f, 2.0f, 0.71f) } }, 0.0f, 0, 0.0f },
            { "Master Glow", { { 0, band (BandType::lowCut, 22.0f, 0.0f, 0.71f, 1) },
                               { 1, band (BandType::lowShelf, 100.0f, 1.0f, 0.6f) },
                               { 3, band (BandType::bell, 400.0f, -0.8f, 0.7f) },
                               { 6, band (BandType::highShelf, 12000.0f, 1.5f, 0.6f) } }, 15.0f, 1, -0.5f },
            { "De-Harsh", { { 4, band (BandType::bell, 2800.0f, 0.0f, 2.0f, 1, -5.0f, -28.0f) },
                            { 5, band (BandType::bell, 6500.0f, 0.0f, 3.0f, 1, -6.0f, -32.0f) } }, 0.0f, 0, 0.0f },
            { "Telephone", { { 0, band (BandType::lowCut, 400.0f, 0.0f, 0.71f, 3) },
                             { 4, band (BandType::bell, 1500.0f, 6.0f, 1.0f) },
                             { 7, band (BandType::highCut, 3200.0f, 0.0f, 0.71f, 3) } }, 40.0f, 2, -4.0f },
            { "Warm Tape", { { 1, band (BandType::lowShelf, 120.0f, 2.0f, 0.71f) },
                             { 6, band (BandType::highShelf, 8000.0f, -2.5f, 0.71f) } }, 35.0f, 3, -1.0f },
            { "Acoustic Clear", { { 0, band (BandType::lowCut, 70.0f, 0.0f, 0.71f, 1) },
                                  { 2, band (BandType::bell, 200.0f, -2.5f, 1.0f) },
                                  { 4, band (BandType::bell, 2500.0f, 1.5f, 0.9f) },
                                  { 6, band (BandType::highShelf, 9000.0f, 2.5f, 0.71f) } }, 0.0f, 0, 0.0f },
            { "Mud Cut", { { 3, band (BandType::bell, 300.0f, -1.0f, 1.0f, 1, -4.0f, -24.0f) } }, 0.0f, 0, 0.0f },
            { "Wide Air", { { 0, band (BandType::lowCut, 120.0f, 0.0f, 0.71f, 1, 0.0f, -24.0f, 4) },
                            { 6, band (BandType::highShelf, 8000.0f, 3.0f, 0.71f, 1, 0.0f, -24.0f, 4) },
                            { 1, band (BandType::lowShelf, 100.0f, 1.0f, 0.71f, 1, 0.0f, -24.0f, 3) } }, 0.0f, 0, 0.0f },
        };
        return presets;
    }
}

namespace
{
    // Toutes les valeurs (id, valeur réelle) imposées par un preset.
    template <typename Fn>
    void forEachPresetValue (int index, Fn&& fn)
    {
        const auto& p = factoryPresets()[(size_t) index];
        for (int b = 0; b < numBands; ++b)
        {
            Preset::Band v;
            v.type = defaultType[(size_t) b];
            v.freq = defaultFreq[(size_t) b];
            bool on = false;
            for (const auto& [i, band] : p.bands)
                if (i == b) { v = band; on = true; }
            fn (bandId (b, "on"), on ? 1.0f : 0.0f);
            fn (bandId (b, "type"), (float) (int) v.type);
            fn (bandId (b, "freq"), v.freq);
            fn (bandId (b, "gain"), v.gain);
            fn (bandId (b, "q"), v.q);
            fn (bandId (b, "slope"), (float) v.slope);
            fn (bandId (b, "stereo"), (float) v.stereo);
            fn (bandId (b, "dyn"), v.dyn);
            fn (bandId (b, "thr"), v.thr);
        }
        fn ("amount", 100.0f);
        fn ("drive", p.drive);
        fn ("character", (float) p.character);
        fn ("output", p.output);
    }
}

juce::AudioProcessorValueTreeState::ParameterLayout FragmentzProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    using juce::AudioParameterFloatAttributes;

    auto dbAttr = AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return dbText (v); }).withLabel ("dB");

    for (int b = 0; b < numBands; ++b)
    {
        const auto name = "Band " + juce::String (b + 1) + " ";
        auto group = std::make_unique<juce::AudioProcessorParameterGroup> ("band" + juce::String (b + 1), "Band " + juce::String (b + 1), " | ");
        group->addChild (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { bandId (b, "on"), 1 }, name + "On", false));
        group->addChild (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { bandId (b, "type"), 1 }, name + "Type", typeNames, (int) defaultType[(size_t) b]));
        group->addChild (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { bandId (b, "freq"), 1 }, name + "Freq", logRange (20.0f, 20000.0f), defaultFreq[(size_t) b],
                                                                      AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return freqText (v); }).withLabel ("Hz")));
        group->addChild (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { bandId (b, "gain"), 1 }, name + "Gain", juce::NormalisableRange<float> (-24.0f, 24.0f, 0.0f), 0.0f, dbAttr));
        group->addChild (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { bandId (b, "q"), 1 }, name + "Q", logRange (0.1f, 18.0f), 0.71f,
                                                                      AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return juce::String (v, v < 10.0f ? 2 : 1); })));
        group->addChild (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { bandId (b, "slope"), 1 }, name + "Slope", slopeNames, 1));
        group->addChild (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { bandId (b, "stereo"), 1 }, name + "Stereo", stereoNames, 0));
        group->addChild (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { bandId (b, "dyn"), 1 }, name + "Dynamic", juce::NormalisableRange<float> (-24.0f, 24.0f, 0.0f), 0.0f,
                                                                      AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return std::abs (v) < 0.05f ? juce::String ("Off") : dbText (v); }).withLabel ("dB")));
        group->addChild (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { bandId (b, "thr"), 1 }, name + "Threshold", juce::NormalisableRange<float> (-60.0f, 0.0f, 0.0f), -24.0f,
                                                                      AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return juce::String (v, 1) + " dB"; }).withLabel ("dB")));
        layout.add (std::move (group));
    }

    layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "amount", 1 }, "Amount", juce::NormalisableRange<float> (0.0f, 200.0f, 0.0f), 100.0f,
                                                             AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return juce::String (juce::roundToInt (v)) + " %"; }).withLabel ("%")));
    layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "drive", 1 }, "Drive", juce::NormalisableRange<float> (0.0f, 100.0f, 0.0f), 0.0f,
                                                             AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return juce::String (juce::roundToInt (v)) + " %"; }).withLabel ("%")));
    layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "character", 1 }, "Character", characterNames, 0));
    layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "output", 1 }, "Output", juce::NormalisableRange<float> (-24.0f, 24.0f, 0.0f), 0.0f, dbAttr));
    return layout;
}

FragmentzProcessor::FragmentzProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      state (*this, nullptr, "FRAGMENTZ", createLayout())
{
    for (int b = 0; b < numBands; ++b)
    {
        auto& p = bandParams[(size_t) b];
        p.on = state.getRawParameterValue (bandId (b, "on"));
        p.type = state.getRawParameterValue (bandId (b, "type"));
        p.freq = state.getRawParameterValue (bandId (b, "freq"));
        p.gain = state.getRawParameterValue (bandId (b, "gain"));
        p.q = state.getRawParameterValue (bandId (b, "q"));
        p.slope = state.getRawParameterValue (bandId (b, "slope"));
        p.stereo = state.getRawParameterValue (bandId (b, "stereo"));
        p.dyn = state.getRawParameterValue (bandId (b, "dyn"));
        p.thr = state.getRawParameterValue (bandId (b, "thr"));
    }
    amountParam = state.getRawParameterValue ("amount");
    driveParam = state.getRawParameterValue ("drive");
    characterParam = state.getRawParameterValue ("character");
    outputParam = state.getRawParameterValue ("output");
}

float FragmentzProcessor::getAmount() const { return amountParam->load() * 0.01f; }
bool FragmentzProcessor::isBandOn (int b) const { return bandParams[(size_t) b].on->load() > 0.5f; }
int FragmentzProcessor::getBandStereo (int b) const { return juce::roundToInt (bandParams[(size_t) b].stereo->load()); }

BandSettings FragmentzProcessor::getBandSettings (int b, bool applyAmount) const
{
    const auto& p = bandParams[(size_t) b];
    BandSettings s;
    s.type = (BandType) juce::jlimit (0, numBandTypes - 1, juce::roundToInt (p.type->load()));
    s.freq = p.freq->load();
    s.gainDb = p.gain->load();
    s.q = p.q->load();
    s.slope = juce::roundToInt (p.slope->load());
    if (applyAmount)
    {
        const double a = getAmount();
        s.gainDb *= a;
        if (isCut (s.type) && a < 1.0)
        {
            const double fEnd = s.type == BandType::lowCut ? 10.0 : 0.49 * getCurrentSampleRate();
            s.freq = std::exp (std::log (fEnd) + (std::log (s.freq) - std::log (fEnd)) * a);
        }
    }
    return s;
}

void FragmentzProcessor::loadPreset (int index)
{
    if (! juce::isPositiveAndBelow (index, getNumPresets()))
        return;
    presetIndex = index;
    forEachPresetValue (index, [this] (const juce::String& id, float value)
    {
        if (auto* p = state.getParameter (id))
            p->setValueNotifyingHost (p->convertTo0to1 (value));
    });
}

bool FragmentzProcessor::isModifiedFromPreset() const
{
    const auto index = presetIndex.load();
    if (! juce::isPositiveAndBelow (index, getNumPresets()))
        return false;
    bool modified = false;
    forEachPresetValue (index, [this, &modified] (const juce::String& id, float value)
    {
        if (modified)
            return;
        if (auto* v = state.getRawParameterValue (id))
        {
            // Une bande éteinte n'est « modifiée » que si on l'allume.
            if (! id.endsWith ("_on") && id.startsWith ("b"))
            {
                const auto onId = id.upToFirstOccurrenceOf ("_", false, false) + "_on";
                if (state.getRawParameterValue (onId)->load() < 0.5f)
                    return;
            }
            if (std::abs (v->load() - value) > 0.01f * juce::jmax (1.0f, std::abs (value)))
                modified = true;
        }
    });
    return modified;
}

const juce::String FragmentzProcessor::getProgramName (int index)
{
    return juce::isPositiveAndBelow (index, getNumPresets()) ? factoryPresets()[(size_t) index].name : juce::String();
}

void FragmentzProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    sr = sampleRate;
    sampleRateUsed = sampleRate;
    smoothCoef = 1.0 - std::exp (-(double) subBlock / (0.025 * sr));
    dynSmooth = 1.0 - std::exp (-(double) subBlock / (0.010 * sr));
    mixStep = 1.0 / (0.02 * sr);
    envAttack = 1.0 - std::exp (-1.0 / (0.004 * sr));
    envRelease = 1.0 - std::exp (-1.0 / (0.120 * sr));
    dcCoef = std::exp (-2.0 * pi * 8.0 / sr);
    outGain.reset (sr, 0.03);
    outGain.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (outputParam->load()));
    driveSmoothed.reset (sr, 0.03);
    driveSmoothed.setCurrentAndTargetValue (driveParam->load() * 0.01f);
    for (auto& s : bands)
        s = BandState();
    adaaPrev = {}; dcX = {}; dcY = {}; tapeLp = {};
    monoTmp.assign ((size_t) juce::jmax (samplesPerBlock, 1), 0.0f);
    preFifo.clear();
    postFifo.clear();
}

bool FragmentzProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto& out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;
    return layouts.getMainInputChannelSet() == out;
}

void FragmentzProcessor::updateBand (int b, BandState& s, double amount)
{
    const auto& p = bandParams[(size_t) b];
    const bool on = p.on->load() > 0.5f;
    const auto type = (BandType) juce::jlimit (0, numBandTypes - 1, juce::roundToInt (p.type->load()));
    const bool partial = type == BandType::notch || type == BandType::bandPass;
    s.mixTarget = on ? (partial ? juce::jmin (1.0, amount) : 1.0) : 0.0;

    if (s.mix <= 0.0 && s.mixTarget <= 0.0)
    {
        s.initialised = false;
        bandDynDb[(size_t) b].store (0.0f, std::memory_order_relaxed);
        return;
    }

    const int slope = juce::roundToInt (p.slope->load());
    const int stereo = juce::roundToInt (p.stereo->load());
    const bool structureChanged = type != s.type || (isCut (type) && slope != s.slope);
    if (structureChanged || stereo != s.stereo || ! s.initialised)
    {
        s.z = {};
        s.sideZ = {};
    }
    s.type = type;
    s.slope = slope;
    s.stereo = stereo;

    BandSettings target;
    target.type = type;
    target.slope = slope;
    target.freq = p.freq->load();
    target.gainDb = hasGain (type) ? p.gain->load() * amount : 0.0;
    target.q = p.q->load();
    if (isCut (type) && amount < 1.0)
    {
        const double fEnd = type == BandType::lowCut ? 10.0 : 0.49 * sr;
        target.freq = std::exp (std::log (fEnd) + (std::log (target.freq) - std::log (fEnd)) * amount);
    }

    const double tLogF = std::log (target.freq), tLogQ = std::log (target.q);
    if (! s.initialised)
    {
        s.logF = tLogF; s.gainDb = target.gainDb; s.logQ = tLogQ;
        s.env = 0.0; s.dynDb = 0.0;
        s.initialised = true;
        s.lastGain = 1.0e9;
    }
    else
    {
        s.logF += (tLogF - s.logF) * smoothCoef;
        s.gainDb += (target.gainDb - s.gainDb) * smoothCoef;
        s.logQ += (tLogQ - s.logQ) * smoothCoef;
    }

    // Part dynamique : niveau dans la zone de la bande (avant la bande), au-delà du seuil.
    const double dyn = hasGain (type) ? p.dyn->load() * amount : 0.0;
    double dynTarget = 0.0;
    s.sideActive = false;
    if (std::abs (dyn) > 0.01)
    {
        const double f = std::clamp (std::exp (s.logF), 10.0, 0.49 * sr);
        const double w0 = 2.0 * pi * f / sr;
        if (type == BandType::lowShelf)       s.side = matchedLowpass (w0, 0.707);
        else if (type == BandType::highShelf) s.side = matchedHighpass (w0, 0.707);
        else                                  s.side = matchedBandpass (w0, std::max (0.7, std::exp (s.logQ)));
        s.sideActive = true;
        const double levelDb = juce::Decibels::gainToDecibels (s.env, -120.0);
        const double over = levelDb - (double) p.thr->load();
        if (over > 0.0)
            dynTarget = (dyn > 0 ? 1.0 : -1.0) * std::min (std::abs (dyn), over * 0.6);
    }
    s.dynDb += (dynTarget - s.dynDb) * dynSmooth;
    bandDynDb[(size_t) b].store ((float) s.dynDb, std::memory_order_relaxed);

    const double gainEff = s.gainDb + s.dynDb;
    if (structureChanged || std::abs (s.logF - s.lastLogF) > 1.0e-6 || std::abs (gainEff - s.lastGain) > 1.0e-5 || std::abs (s.logQ - s.lastLogQ) > 1.0e-6)
    {
        BandSettings now = target;
        now.freq = std::exp (s.logF);
        now.gainDb = gainEff;
        now.q = std::exp (s.logQ);
        s.numSections = designBand (now, sr, s.coeffs);
        s.lastLogF = s.logF; s.lastGain = gainEff; s.lastLogQ = s.logQ;
    }
}

void FragmentzProcessor::processBand (BandState& s, float* L, float* R, int numChannels, int n)
{
    const int ns = s.numSections;
    auto filter = [&s, ns] (double x, int ch) noexcept
    {
        for (int k = 0; k < ns; ++k)
        {
            const auto& c = s.coeffs[(size_t) k];
            auto& z = s.z[(size_t) ch][(size_t) k];
            const double y = c.b0 * x + z[0];
            z[0] = c.b1 * x - c.a1 * y + z[1];
            z[1] = c.b2 * x - c.a2 * y;
            x = y;
        }
        return x;
    };

    const bool runSide = s.sideActive;

    // Mono : pas de side ; gauche, droite, mid et stéréo traitent le canal unique.
    const int mode = numChannels < 2 ? (s.stereo == 4 ? -1 : 0) : s.stereo;
    if (mode < 0)
        return;

    for (int i = 0; i < n; ++i)
    {
        if (s.mix != s.mixTarget)
            s.mix = s.mix < s.mixTarget ? std::min (s.mixTarget, s.mix + mixStep) : std::max (s.mixTarget, s.mix - mixStep);
        const double m = s.mix;

        double l = L[i], r = numChannels > 1 ? R[i] : 0.0;

        if (runSide)
        {
            const double det = mode == 1 ? l : mode == 2 ? r : mode == 4 ? 0.5 * (l - r) : (numChannels > 1 ? 0.5 * (l + r) : l);
            const auto& c = s.side;
            const double y = c.b0 * det + s.sideZ[0];
            s.sideZ[0] = c.b1 * det - c.a1 * y + s.sideZ[1];
            s.sideZ[1] = c.b2 * det - c.a2 * y;
            const double a = std::abs (y);
            s.env += (a > s.env ? envAttack : envRelease) * (a - s.env);
        }

        switch (mode)
        {
            case 0:
                l += (filter (l, 0) - l) * m;
                if (numChannels > 1) r += (filter (r, 1) - r) * m;
                break;
            case 1: l += (filter (l, 0) - l) * m; break;
            case 2: r += (filter (r, 1) - r) * m; break;
            case 3:
            case 4:
            {
                double mid = 0.5 * (l + r), side = 0.5 * (l - r);
                if (mode == 3) mid += (filter (mid, 0) - mid) * m;
                else           side += (filter (side, 0) - side) * m;
                l = mid + side;
                r = mid - side;
                break;
            }
            default: break;
        }

        L[i] = (float) l;
        if (numChannels > 1) R[i] = (float) r;
    }
}

void FragmentzProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int numChannels = juce::jmin (buffer.getNumChannels(), getTotalNumOutputChannels(), 2);
    const int numSamples = buffer.getNumSamples();
    for (int ch = getTotalNumInputChannels(); ch < buffer.getNumChannels(); ++ch)
        buffer.clear (ch, 0, numSamples);
    if (numChannels == 0 || numSamples == 0)
        return;

    float* L = buffer.getWritePointer (0);
    float* R = numChannels > 1 ? buffer.getWritePointer (1) : nullptr;
    const bool analyze = analyzerWanted.load (std::memory_order_relaxed);

    auto pushMono = [&] (AnalyzerFifo& fifo)
    {
        if ((int) monoTmp.size() < numSamples)
            return;
        for (int i = 0; i < numSamples; ++i)
            monoTmp[(size_t) i] = R != nullptr ? 0.5f * (L[i] + R[i]) : L[i];
        fifo.push (monoTmp.data(), numSamples);
    };

    if (analyze)
        pushMono (preFifo);

    const double amount = juce::jlimit (0.0f, 2.0f, amountParam->load() * 0.01f);

    for (int start = 0; start < numSamples; start += subBlock)
    {
        const int n = juce::jmin (subBlock, numSamples - start);
        for (int b = 0; b < numBands; ++b)
        {
            auto& s = bands[(size_t) b];
            updateBand (b, s, amount);
            if (s.mix > 0.0 || s.mixTarget > 0.0)
                processBand (s, L + start, R != nullptr ? R + start : nullptr, numChannels, n);
        }
    }

    // Couleur d'époque (après l'égaliseur), puis volume de sortie.
    const int character = juce::roundToInt (characterParam->load());
    driveSmoothed.setTargetValue (driveParam->load() * 0.01f);
    outGain.setTargetValue (juce::Decibels::decibelsToGain (outputParam->load()));
    const bool colour = character > 0 && (driveSmoothed.getCurrentValue() > 0.0f || driveSmoothed.getTargetValue() > 0.0f);

    for (int i = 0; i < numSamples; ++i)
    {
        const float d = driveSmoothed.getNextValue();
        const float g = outGain.getNextValue();
        for (int ch = 0; ch < numChannels; ++ch)
        {
            float* data = ch == 0 ? L : R;
            float x = data[i];
            if (colour && d > 0.0f)
            {
                const double drive = juce::Decibels::decibelsToGain (d * 18.0);
                const double xin = x * drive;
                double& prev = adaaPrev[(size_t) ch];
                double y;
                auto f = [character] (double v)
                {
                    switch (character)
                    {
                        case 1: return (std::tanh (v + tubeBias) - tubeTanhBias) / tubeNorm;
                        case 2: return std::tanh (v);
                        default: return v / std::sqrt (1.0 + v * v);
                    }
                };
                auto F = [character] (double v)
                {
                    switch (character)
                    {
                        case 1: return (logCosh (v + tubeBias) - v * tubeTanhBias) / tubeNorm;
                        case 2: return logCosh (v);
                        default: return std::sqrt (1.0 + v * v);
                    }
                };
                const double dx = xin - prev;
                y = std::abs (dx) > 1.0e-5 ? (F (xin) - F (prev)) / dx : f (0.5 * (xin + prev));
                prev = xin;
                double wet = y / drive;

                if (character == 1)
                {
                    // Le biais du tube crée du continu : coupe-bas à 8 Hz sur la partie saturée.
                    const double out = wet - dcX[(size_t) ch] + dcCoef * dcY[(size_t) ch];
                    dcX[(size_t) ch] = wet;
                    dcY[(size_t) ch] = out;
                    wet = out;
                }
                else if (character == 3)
                {
                    // Bande : l'aigu s'arrondit quand on pousse.
                    const double fc = 20000.0 - 11000.0 * d;
                    const double a = 1.0 - std::exp (-2.0 * pi * std::min (fc, 0.45 * sr) / sr);
                    tapeLp[(size_t) ch] += a * (wet - tapeLp[(size_t) ch]);
                    wet = tapeLp[(size_t) ch];
                }

                const double w = std::min (1.0, (double) d * 5.0);
                x = (float) (x + (wet - x) * w);
            }
            data[i] = x * g;
        }
    }

    // Garde-fou : jamais de valeur non finie vers l'hôte.
    for (int ch = 0; ch < numChannels; ++ch)
    {
        const float* d = buffer.getReadPointer (ch);
        for (int i = 0; i < numSamples; ++i)
            if (! std::isfinite (d[i]))
            {
                for (auto& s : bands) s = BandState();
                adaaPrev = {}; dcX = {}; dcY = {}; tapeLp = {};
                buffer.clear();
                return;
            }
    }

    if (analyze)
        pushMono (postFifo);
}

juce::AudioProcessorEditor* FragmentzProcessor::createEditor()
{
    return new FragmentzEditor (*this);
}

void FragmentzProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto copy = state.copyState();
    copy.setProperty ("preset", presetIndex.load(), nullptr);
    if (auto xml = copy.createXml())
        copyXmlToBinary (*xml, destData);
}

void FragmentzProcessor::setStateInformation (const void* data, int sizeInBytes)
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
