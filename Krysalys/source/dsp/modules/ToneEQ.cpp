#include "ToneEQ.h"
#include "../../ui/fables/FablesTheme.h"

#include "../ParamFormat.h"

#include <complex>

namespace
{
    constexpr int controlInterval = 16;
    constexpr float shelfQ = 0.707f;
    constexpr float bellQ = 0.8f;       // cloche large et musicale
    constexpr float tiltQ = 0.5f;       // pente très douce
    constexpr float filterQ = 0.8f;     // une pointe de résonance quand on balaie le filtre
    constexpr float tiltPivotHz = 1000.0f;
    constexpr float maxGainDb = 24.0f;
    constexpr float maxMakeUpCutDb = 15.0f, maxMakeUpBoostDb = 9.0f;  // bornes de la compensation de niveau
    constexpr float butterworthQ1 = 0.5412f, butterworthQ2 = 1.3066f;  // 24 dB/oct sans bosse

    // Limiteur doux : rien sous 0 dBFS, puis une courbe qui tend vers +6 dBFS (jamais de valeur qui s'envole).
    inline float softLimit (float x) noexcept
    {
        const auto a = std::abs (x);

        if (a <= 1.0f)
            return x;

        const auto over = a - 1.0f;
        return std::copysign (1.0f + over / (1.0f + over), x);
    }

    // Filtre « DJ » : -100 = passe-bas à 150 Hz, 0 = rien, +100 = passe-haut à 3 kHz.
    float lowPassCutoff (float filter) noexcept
    {
        return filter < 0.0f ? 20000.0f * std::pow (150.0f / 20000.0f, -filter * 0.01f) : 22000.0f;
    }

    float highPassCutoff (float filter) noexcept
    {
        return filter > 0.0f ? 20.0f * std::pow (3000.0f / 20.0f, filter * 0.01f) : 20.0f;
    }

    juce::String filterText (float filter)
    {
        if (std::abs (filter) < 0.5f)
            return "Off";

        return filter < 0.0f ? "LP " + ParamFormat::hz (lowPassCutoff (filter))
                             : "HP " + ParamFormat::hz (highPassCutoff (filter));
    }
}

ToneEQ::ToneEQ()
    : EffectModule ("eq", "Tone EQ", Fables::eq)
{
    // Modes nettement plus marqués qu'avant la v12 (environ le double), et Extreme : une courbe en sourire radicale.
    declareModes ({
        { "Dark", { { "low", 4.0f }, { "lowfreq", 150.0f }, { "mid", 0.0f }, { "high", -12.0f }, { "highfreq", 4500.0f },
                    { "tilt", -4.0f }, { "filter", -35.0f }, { "slope", 0.0f }, { "mix", 100.0f } } },
        { "Warm", { { "low", 6.0f }, { "lowfreq", 120.0f }, { "mid", -2.0f }, { "high", -5.0f }, { "highfreq", 7000.0f },
                    { "tilt", -6.0f }, { "filter", 0.0f }, { "slope", 0.0f }, { "mix", 100.0f } } },
        { "Bright", { { "low", -3.0f }, { "lowfreq", 150.0f }, { "mid", 0.0f }, { "high", 9.0f }, { "highfreq", 6000.0f },
                      { "tilt", 4.0f }, { "filter", 0.0f }, { "slope", 0.0f }, { "mix", 100.0f } } },
        { "Air", { { "low", 0.0f }, { "lowfreq", 150.0f }, { "mid", 0.0f }, { "high", 12.0f }, { "highfreq", 10000.0f },
                   { "tilt", 2.0f }, { "filter", 20.0f }, { "slope", 0.0f }, { "mix", 100.0f } } },
        { "Extreme", { { "low", 14.0f }, { "lowfreq", 90.0f }, { "mid", -10.0f }, { "midfreq", 900.0f }, { "high", 16.0f },
                       { "highfreq", 8000.0f }, { "tilt", 0.0f }, { "filter", 15.0f }, { "slope", 1.0f }, { "mix", 100.0f } } },
    });

    // Shine : plus d'aigus et une pente plus claire (à gauche : plus sombre).
    declareMacro ("Shine");
    declareCategory (ModuleCategory::color);

    // Fenêtre avancée en groupes (brief v11 §5).
    declareGroup ("Levels", { "low", "mid", "high", "tilt" });
    declareGroup ("Frequencies", { "lowfreq", "midfreq", "highfreq" });
    declareGroup ("Filter", { "filter", "slope", "mix" });
}

// Shine : course non linéaire, fine autour du milieu (« subtil »), très forte aux deux bouts (« radical »).
float ToneEQ::shineAmount() const noexcept
{
    const auto m = 2.0f * (getMacro() - 0.5f);
    return 0.35f * m + 0.65f * m * m * m;
}

float ToneEQ::shineHighDb() const noexcept
{
    return juce::jlimit (-maxGainDb, maxGainDb, highParam->load() + 18.0f * shineAmount());
}

float ToneEQ::shineTiltDb() const noexcept
{
    return juce::jlimit (-maxGainDb, maxGainDb, tiltParam->load() + 8.0f * shineAmount());
}

void ToneEQ::addModuleParameters (juce::AudioProcessorParameterGroup& group)
{
    const juce::NormalisableRange<float> gainRange (-maxGainDb, maxGainDb, 0.1f);

    addKnob (group, "low", "Low", gainRange, 0.0f, ParamFormat::db);
    addKnob (group, "mid", "Mid", gainRange, 0.0f, ParamFormat::db);
    addKnob (group, "high", "High", gainRange, 0.0f, ParamFormat::db);
    addKnob (group, "tilt", "Tilt", gainRange, 0.0f, ParamFormat::db);
    addKnob (group, "lowfreq", "Low freq", ParamFormat::skewed (30.0f, 600.0f, 150.0f), 150.0f, ParamFormat::hz);
    addKnob (group, "midfreq", "Mid freq", ParamFormat::skewed (200.0f, 5000.0f, 1000.0f), 1000.0f, ParamFormat::hz);
    addKnob (group, "highfreq", "High freq", ParamFormat::skewed (1500.0f, 16000.0f, 6000.0f), 7000.0f, ParamFormat::hz);
    addKnob (group, "filter", "Filter", juce::NormalisableRange<float> (-100.0f, 100.0f, 0.1f), 0.0f, filterText);
    addChoice (group, "slope", "Slope", { "12 dB/oct", "24 dB/oct" }, 0);
}

void ToneEQ::attachModule (juce::AudioProcessorValueTreeState& apvts)
{
    lowParam = apvts.getRawParameterValue (paramId ("low"));
    lowFreqParam = apvts.getRawParameterValue (paramId ("lowfreq"));
    midParam = apvts.getRawParameterValue (paramId ("mid"));
    midFreqParam = apvts.getRawParameterValue (paramId ("midfreq"));
    highParam = apvts.getRawParameterValue (paramId ("high"));
    highFreqParam = apvts.getRawParameterValue (paramId ("highfreq"));
    tiltParam = apvts.getRawParameterValue (paramId ("tilt"));
    filterParam = apvts.getRawParameterValue (paramId ("filter"));
    slopeParam = apvts.getRawParameterValue (paramId ("slope"));
}

void ToneEQ::prepareModule (const juce::dsp::ProcessSpec& spec)
{
    sampleRate = spec.sampleRate;

    for (auto* s : { &lowDb, &midDb, &highDb, &tiltDb })
        s->reset (sampleRate, 0.05);

    filter.reset (sampleRate, 0.08);
    slope.reset (sampleRate, 0.05);

    for (auto* s : { &lowHz, &midHz, &highHz })
        s->reset (sampleRate, 0.05);
}

void ToneEQ::resetModule() noexcept
{
    lowDb.setCurrentAndTargetValue (lowParam->load());
    midDb.setCurrentAndTargetValue (midParam->load());
    highDb.setCurrentAndTargetValue (shineHighDb());
    tiltDb.setCurrentAndTargetValue (shineTiltDb());
    filter.setCurrentAndTargetValue (filterParam->load());
    slope.setCurrentAndTargetValue (slopeParam->load());
    lowHz.setCurrentAndTargetValue (lowFreqParam->load());
    midHz.setCurrentAndTargetValue (midFreqParam->load());
    highHz.setCurrentAndTargetValue (highFreqParam->load());

    for (auto& channel : states)
        for (auto& s : channel)
            s = {};

    computeCoeffs (coeffs, makeUpGain);
}

void ToneEQ::computeCoeffs (BandCoeffs& out, float& makeUp) const noexcept
{
    const auto nyquistGuard = (float) sampleRate * 0.45f;

    auto warp = [&] (float hz) { return std::tan (juce::MathConstants<float>::pi * juce::jmin (hz, nyquistGuard) / (float) sampleRate); };

    // Un filtre d'état variable = (g, k) + mélange (m0, m1, m2) : on garde g et k pour calculer la courbe.
    struct Shape { float g, k, m0, m1, m2; };

    auto make = [] (const Shape& sh)
    {
        Coeffs c;
        c.a1 = 1.0f / (1.0f + sh.g * (sh.g + sh.k));
        c.a2 = sh.g * c.a1;
        c.a3 = sh.g * c.a2;
        c.m0 = sh.m0;
        c.m1 = sh.m1;
        c.m2 = sh.m2;
        return c;
    };

    auto lowShelfShape = [&] (float hz, float db, float q)
    {
        const auto A = juce::Decibels::decibelsToGain (db * 0.5f);
        const auto k = 1.0f / q;
        return Shape { warp (hz) / std::sqrt (A), k, 1.0f, k * (A - 1.0f), A * A - 1.0f };
    };

    auto highShelfShape = [&] (float hz, float db, float q)
    {
        const auto A = juce::Decibels::decibelsToGain (db * 0.5f);
        const auto k = 1.0f / q;
        return Shape { warp (hz) * std::sqrt (A), k, A * A, k * (1.0f - A) * A, 1.0f - A * A };
    };

    const auto midA = juce::Decibels::decibelsToGain (midDb.getCurrentValue() * 0.5f);
    const auto bellK = 1.0f / (bellQ * midA);
    const auto filterNow = filter.getCurrentValue();
    const auto steep = juce::jlimit (0.0f, 1.0f, slope.getCurrentValue());  // 0 = 12 dB/oct, 1 = 24 dB/oct

    const std::array<Shape, 4> gains {
        lowShelfShape (lowHz.getCurrentValue(), lowDb.getCurrentValue(), shelfQ),
        Shape { warp (midHz.getCurrentValue()), bellK, 1.0f, bellK * (midA * midA - 1.0f), 0.0f },
        highShelfShape (highHz.getCurrentValue(), highDb.getCurrentValue(), shelfQ),
        // Tilt : un shelf aigu très doux autour du pivot ; la compensation ci-dessous recentre le tout.
        highShelfShape (tiltPivotHz, tiltDb.getCurrentValue(), tiltQ),
    };

    out[lowShelf] = make (gains[0]);
    out[bell] = make (gains[1]);
    out[highShelf] = make (gains[2]);
    out[tilt] = make (gains[3]);

    // Filtre : en 12 dB/oct, un étage (Q 0,8, une pointe de résonance) ; en 24 dB/oct, deux étages Butterworth
    // (aucune bosse, donc aucune auto-oscillation). Le second étage glisse de « transparent » à « filtre ».
    const auto k1 = 1.0f / juce::jmap (steep, filterQ, butterworthQ1);
    const auto k2 = 1.0f / butterworthQ2;
    const auto lpG = warp (lowPassCutoff (filterNow)), hpG = warp (highPassCutoff (filterNow));

    out[lowPass] = make ({ lpG, k1, 0.0f, 0.0f, 1.0f });
    out[highPass] = make ({ hpG, k1, 1.0f, -k1, -1.0f });
    out[lowPass2] = make ({ lpG, k2, 1.0f - steep, 0.0f, steep });
    out[highPass2] = make ({ hpG, k2, 1.0f, -k2 * steep, -steep });

    // Compensation de niveau : gain moyen (en dB) de la courbe des réglages de gain sur 8 points de 60 Hz à 10 kHz,
    // retiré en sortie. Les filtres n'y entrent pas (fermer le filtre doit s'entendre).
    // Réponse exacte d'un étage : H = m0 + (m1 s + m2) / (s² + k s + 1), avec s = j tan (pi f / fs) / g.
    float sumDb = 0.0f;
    constexpr int points = 8;

    for (int i = 0; i < points; ++i)
    {
        const auto hz = 60.0f * std::pow (10000.0f / 60.0f, (float) i / (float) (points - 1));
        const auto t = std::tan (juce::MathConstants<float>::pi * juce::jmin (hz, nyquistGuard) / (float) sampleRate);
        std::complex<float> h { 1.0f, 0.0f };

        for (const auto& sh : gains)
        {
            const std::complex<float> sv { 0.0f, t / sh.g };
            h *= sh.m0 + (sh.m1 * sv + sh.m2) / (sv * sv + sh.k * sv + 1.0f);
        }

        sumDb += juce::Decibels::gainToDecibels (std::abs (h), -60.0f);
    }

    makeUp = juce::Decibels::decibelsToGain (juce::jlimit (-maxMakeUpCutDb, maxMakeUpBoostDb, -sumDb / (float) points));
}

void ToneEQ::processWet (juce::dsp::AudioBlock<float> block) noexcept
{
    lowDb.setTargetValue (lowParam->load());
    midDb.setTargetValue (midParam->load());
    highDb.setTargetValue (shineHighDb());
    tiltDb.setTargetValue (shineTiltDb());
    filter.setTargetValue (filterParam->load());
    slope.setTargetValue (slopeParam->load());
    lowHz.setTargetValue (lowFreqParam->load());
    midHz.setTargetValue (midFreqParam->load());
    highHz.setTargetValue (highFreqParam->load());

    const auto numChannels = juce::jmin ((int) block.getNumChannels(), (int) states.size());
    const auto numSamples = (int) block.getNumSamples();

    for (int start = 0; start < numSamples; start += controlInterval)
    {
        const auto count = juce::jmin (controlInterval, numSamples - start);

        // Réglages en mouvement : on avance les lissages et on recalcule les filtres tous les 16 échantillons.
        const bool moving = lowDb.isSmoothing() || midDb.isSmoothing() || highDb.isSmoothing() || tiltDb.isSmoothing()
                         || filter.isSmoothing() || slope.isSmoothing() || lowHz.isSmoothing() || midHz.isSmoothing() || highHz.isSmoothing();

        BandCoeffs target;
        auto targetMakeUp = makeUpGain;

        if (moving)
        {
            for (auto* s : { &lowDb, &midDb, &highDb, &tiltDb, &filter, &slope })
                s->skip (count);

            for (auto* s : { &lowHz, &midHz, &highHz })
                s->skip (count);

            computeCoeffs (target, targetMakeUp);

            for (int b = 0; b < numBands; ++b)
                coeffSteps[(size_t) b] = Coeffs::stepTowards (coeffs[(size_t) b], target[(size_t) b], (float) count);

            makeUpStep = (targetMakeUp - makeUpGain) / (float) count;
        }

        // Gauche et droite dans la même boucle, sur des copies locales : deux chaînes de calcul indépendantes que le
        // processeur mène de front (Suite 1, CPU). Mêmes calculs, dans le même ordre, qu'avant.
        auto runBands = [] (float v, std::array<State, numBands>& st, const BandCoeffs& cf, float gain) noexcept
        {
            auto y = st[lowShelf].process (v, cf[lowShelf]);
            y = st[bell].process (y, cf[bell]);
            y = st[highShelf].process (y, cf[highShelf]);
            y = st[tilt].process (y, cf[tilt]) * gain;
            y = st[highPass].process (y, cf[highPass]);
            y = st[highPass2].process (y, cf[highPass2]);
            y = st[lowPass].process (y, cf[lowPass]);
            return softLimit (st[lowPass2].process (y, cf[lowPass2]));
        };

        if (numChannels == 2)
        {
            auto* left = block.getChannelPointer (0) + start;
            auto* right = block.getChannelPointer (1) + start;
            auto stL = states[0], stR = states[1];
            auto cf = coeffs;
            auto gain = makeUpGain;

            for (int i = 0; i < count; ++i)
            {
                if (moving)
                {
                    for (int b = 0; b < numBands; ++b)
                        cf[(size_t) b].add (coeffSteps[(size_t) b]);

                    gain += makeUpStep;
                }

                left[i] = runBands (left[i], stL, cf, gain);
                right[i] = runBands (right[i], stR, cf, gain);
            }

            states[0] = stL;
            states[1] = stR;
        }
        else
        {
            for (int c = 0; c < numChannels; ++c)
            {
                auto* data = block.getChannelPointer ((size_t) c) + start;
                auto st = states[(size_t) c];
                auto cf = coeffs;
                auto gain = makeUpGain;

                for (int i = 0; i < count; ++i)
                {
                    if (moving)
                    {
                        for (int b = 0; b < numBands; ++b)
                            cf[(size_t) b].add (coeffSteps[(size_t) b]);

                        gain += makeUpStep;
                    }

                    data[i] = runBands (data[i], st, cf, gain);
                }

                states[(size_t) c] = st;
            }
        }

        // Fin du pas : on se cale exactement sur la cible (pas de dérive d'arrondi).
        if (moving)
        {
            coeffs = target;
            makeUpGain = targetMakeUp;
        }
    }
}
