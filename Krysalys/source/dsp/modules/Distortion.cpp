#include "Distortion.h"
#include "../../ui/fables/FablesTheme.h"

namespace
{
    constexpr float maxDriveDb = 36.0f;
    constexpr double tubeBias = 0.3;
    constexpr float minToneHz = 900.0f;
    constexpr float maxToneHz = 20000.0f;

    // Saturation douce : fraction rationnelle proche de tanh, qui atteint ±1 en ±3 avec une pente nulle (pas de
    // cassure). Sa primitive est simple (un logarithme), ce qui permet l'anti-aliasing par primitive (ADAA).
    //   s(x) = x (27 + x²) / (27 + 9 x²) = x / 9 + 24 x / (9 x² + 27)        pour |x| <= 3
    //   S(x) = x² / 18 + (4 / 3) ln ((9 x² + 27) / 27)                          (S(0) = 0)
    inline double softShape (double x) noexcept
    {
        if (x >= 3.0) return 1.0;
        if (x <= -3.0) return -1.0;
        const auto x2 = x * x;
        return x * (27.0 + x2) / (27.0 + 9.0 * x2);
    }

    const double softAt3 = 0.5 + (4.0 / 3.0) * std::log (108.0 / 27.0);

    inline double softIntegral (double x) noexcept
    {
        const auto a = std::abs (x);

        if (a >= 3.0)
            return softAt3 + (a - 3.0);

        return a * a / 18.0 + (4.0 / 3.0) * std::log ((9.0 * a * a + 27.0) / 27.0);
    }

    // ADAA de la courbe douce : (S(x) - S(p)) / (x - p), calculé sans soustraire deux logarithmes voisins.
    //   S(x) - S(p) = (x² - p²) / 18 + (4 / 3) ln (1 + u),   u = 9 (x² - p²) / (9 p² + 27)
    // donc, avec x² - p² = (x - p)(x + p) :
    //   (S(x) - S(p)) / (x - p) = (x + p) / 18 + (4 / 3) · 9 (x + p) / (9 p² + 27) · ln (1 + u) / u
    // Pour |u| < 0,1 (le cas courant à 2x), ln (1 + u) / u est une série de 8 termes (erreur < 1e-9) : plus de
    // logarithme ni de division par un écart minuscule. Hors de [-3, 3], primitives exactes (la courbe y est plate).
    inline double softAntialiased (double x, double p) noexcept
    {
        if (std::abs (x) >= 3.0 || std::abs (p) >= 3.0)
            return (softIntegral (x) - softIntegral (p)) / (x - p);

        const auto sum = x + p;
        const auto scale = 9.0 * sum / (9.0 * p * p + 27.0);
        const auto u = scale * (x - p);
        double logRatio;  // ln (1 + u) / u

        if (std::abs (u) < 0.1)
            logRatio = 1.0 + u * (-1.0 / 2.0 + u * (1.0 / 3.0 + u * (-1.0 / 4.0 + u * (1.0 / 5.0
                           + u * (-1.0 / 6.0 + u * (1.0 / 7.0 + u * (-1.0 / 8.0)))))));
        else
            logRatio = std::log1p (u) / u;

        return sum / 18.0 + (4.0 / 3.0) * scale * logRatio;
    }

    const double tubeOffset = softShape (tubeBias);
    const double tubeIntegralOffset = softIntegral (tubeBias);

    float driveToGain (float percent) noexcept
    {
        return juce::Decibels::decibelsToGain (percent * 0.01f * maxDriveDb);
    }

    float toneToCutoff (float percent, double sampleRate) noexcept
    {
        const auto hz = minToneHz * std::pow (maxToneHz / minToneHz, percent * 0.01f);
        return juce::jmin (hz, (float) sampleRate * 0.45f);
    }
}

Distortion::Distortion()
    : EffectModule ("dist", "Distortion", Fables::distortion)
{
    // Courbes actuelles : 0 Soft, 1 Hard, 2 Tube, 3 Fold (refonte multi-styles à l'étape 4).
    declareModes ({
        { "Soft", { { "type", 0.0f }, { "drive", 25.0f }, { "tone", 55.0f }, { "mix", 60.0f } } },
        { "Warm", { { "type", 2.0f }, { "drive", 20.0f }, { "tone", 35.0f }, { "mix", 50.0f } } },
        { "Tube", { { "type", 2.0f }, { "drive", 45.0f }, { "tone", 55.0f }, { "mix", 70.0f } } },
        { "Hard", { { "type", 1.0f }, { "drive", 50.0f }, { "tone", 60.0f }, { "mix", 70.0f } } },
        { "Crystal", { { "type", 3.0f }, { "drive", 30.0f }, { "tone", 85.0f }, { "mix", 40.0f } } },
        { "Extreme", { { "type", 1.0f }, { "drive", 90.0f }, { "tone", 70.0f }, { "mix", 80.0f } } },
    });

    // Heat : plus de drive (à gauche : plus propre).
    declareMacro ("Heat");

    // Fenêtre avancée : un seul groupe (4 réglages, brief v11 §5).
    declareGroup ("Drive", { "type", "drive", "tone", "mix" });
    declareCategory (ModuleCategory::color);
}

float Distortion::heatDrive() const noexcept
{
    return juce::jlimit (0.0f, 100.0f, driveParam->load() + 60.0f * (getMacro() - 0.5f));
}

void Distortion::addModuleParameters (juce::AudioProcessorParameterGroup& group)
{
    addKnob (group, "drive", "Drive", 40.0f);
    addKnob (group, "tone", "Tone", 60.0f);
    addChoice (group, "type", "Type", { "Soft", "Hard", "Tube", "Fold" }, tube);
}

void Distortion::attachModule (juce::AudioProcessorValueTreeState& apvts)
{
    driveParam = apvts.getRawParameterValue (paramId ("drive"));
    toneParam = apvts.getRawParameterValue (paramId ("tone"));
    typeParam = apvts.getRawParameterValue (paramId ("type"));
}

void Distortion::prepareModule (const juce::dsp::ProcessSpec& spec)
{
    sampleRate = spec.sampleRate;

    // Filtres demi-bande en qualité normale (-70 dB de réjection), latence entière pour aligner le dry exactement.
    oversampling.prepare (spec.numChannels, spec.maximumBlockSize);

    const auto oversampledRate = sampleRate * (double) HalfbandOversampler::factor;
    driveGain.reset (oversampledRate, 0.05);
    toneCutoff.reset (sampleRate, 0.05);
    typeFadeLength = juce::jmax (1, (int) (oversampledRate * 0.02));

    dcCoeff = 1.0f - juce::MathConstants<float>::twoPi * 10.0f / (float) sampleRate;
    toneState.assign (spec.numChannels, 0.0f);
    dcLastIn.assign (spec.numChannels, 0.0f);
    dcLastOut.assign (spec.numChannels, 0.0f);
    adaaInput.assign (spec.numChannels, 0.0);

    const auto maxUpSamples = (size_t) spec.maximumBlockSize * HalfbandOversampler::factor;

    for (auto* curve : { &driveCurve, &makeUpCurve, &previousMakeUpCurve, &fadeCurve })
        curve->assign (maxUpSamples, 0.0f);
}

void Distortion::resetModule() noexcept
{
    oversampling.reset();

    std::fill (toneState.begin(), toneState.end(), 0.0f);
    std::fill (dcLastIn.begin(), dcLastIn.end(), 0.0f);
    std::fill (dcLastOut.begin(), dcLastOut.end(), 0.0f);
    std::fill (adaaInput.begin(), adaaInput.end(), 0.0);

    driveGain.setCurrentAndTargetValue (driveToGain (heatDrive()));
    toneCutoff.setCurrentAndTargetValue (toneToCutoff (toneParam->load(), sampleRate));

    currentType = previousType = juce::jlimit (0, 3, (int) typeParam->load());
    typeFadeRemaining = 0;
}

int Distortion::getModuleLatency() const noexcept
{
    return juce::roundToInt (oversampling.getLatencyInSamples());
}

double Distortion::shape (int type, double x) noexcept
{
    switch (type)
    {
        case hard: return juce::jlimit (-1.0, 1.0, x);
        case tube: return softShape (x + tubeBias) - tubeOffset;  // asymétrique : harmoniques paires
        case fold: return std::sin (x * juce::MathConstants<double>::halfPi);
        default:   return softShape (x);
    }
}

// Primitive de chaque courbe (nulle en 0), pour l'ADAA.
double Distortion::integral (int type, double x) noexcept
{
    switch (type)
    {
        case hard:
        {
            const auto a = std::abs (x);
            return a <= 1.0 ? 0.5 * x * x : a - 0.5;
        }

        case tube: return softIntegral (x + tubeBias) - tubeIntegralOffset - tubeOffset * x;
        case fold: return (2.0 / juce::MathConstants<double>::pi) * (1.0 - std::cos (x * juce::MathConstants<double>::halfPi));
        default:   return softIntegral (x);
    }
}

// ADAA du premier ordre : moyenne exacte de la courbe entre deux échantillons, (F(x) - F(x_prec)) / (x - x_prec).
// Elle atténue fortement le repliement (aliasing) des harmoniques ; quand les deux échantillons sont presque égaux,
// on prend la courbe au milieu (même valeur, sans division instable). Retard d'un demi-échantillon suréchantillonné.
// Suite 1 (CPU) : Soft et Tube passent par softAntialiased (pas de logarithme dans le cas courant) ; plus de primitive
// mémorisée d'un échantillon à l'autre.
double Distortion::antialiased (int type, double x, double previousX) noexcept
{
    const auto dx = x - previousX;

    if (std::abs (dx) < 1.0e-6)
        return shape (type, 0.5 * (x + previousX));

    switch (type)
    {
        case soft: return softAntialiased (x, previousX);
        case tube: return softAntialiased (x + tubeBias, previousX + tubeBias) - tubeOffset;
        default:   return (integral (type, x) - integral (type, previousX)) / dx;
    }
}

double Distortion::transferCurve (int type, float drivePercent, double x) noexcept
{
    type = juce::jlimit (0, 3, type);
    const auto drive = driveToGain (drivePercent);
    return shape (type, x * drive) * makeUpGain (type, drive);
}

// Compensation : garde un niveau de sortie à peu près constant quand on monte le Drive.
float Distortion::makeUpGain (int type, float drive) noexcept
{
    if (type == fold)
        return 0.5f;  // Q7 : 0,7 avant (le mode Crystal sortait 3,5 dB au-dessus de l'entrée)

    constexpr double reference = 0.25;
    return (float) (reference / shape (type, reference * drive));
}

void Distortion::processWet (juce::dsp::AudioBlock<float> block) noexcept
{
    driveGain.setTargetValue (driveToGain (heatDrive()));
    toneCutoff.setTargetValue (toneToCutoff (toneParam->load(), sampleRate));

    const auto type = juce::jlimit (0, 3, (int) typeParam->load());

    if (type != currentType)
    {
        previousType = currentType;
        currentType = type;
        typeFadeRemaining = typeFadeLength;
    }

    // Waveshaping à 2x la fréquence d'échantillonnage, avec ADAA, pour limiter l'aliasing.
    auto upBlock = oversampling.processSamplesUp (block);
    const auto upChannels = juce::jmin (upBlock.getNumChannels(), adaaInput.size());
    const auto upSamples = upBlock.getNumSamples();

    // Drive, compensation et fondu de type : une fois par échantillon suréchantillonné, communs aux canaux (la
    // compensation n'est recalculée que si le Drive bouge). Puis un canal entier à la suite (Suite 1, CPU).
    const bool driveMoving = driveGain.isSmoothing();
    const bool anyFade = typeFadeRemaining > 0;
    auto drive = driveGain.getCurrentValue();
    auto makeUp = makeUpGain (currentType, drive);
    const auto fadeLength = typeFadeLength;
    auto fadeRemaining = typeFadeRemaining;

    if (driveMoving || anyFade)
    {
        for (size_t i = 0; i < upSamples; ++i)
        {
            if (driveMoving)
            {
                drive = driveGain.getNextValue();
                makeUp = makeUpGain (currentType, drive);
            }

            const bool fading = fadeRemaining > 0;
            driveCurve[i] = drive;
            makeUpCurve[i] = makeUp;
            fadeCurve[i] = fading ? (float) fadeRemaining / (float) fadeLength : 0.0f;
            previousMakeUpCurve[i] = fading ? makeUpGain (previousType, drive) : 0.0f;

            if (fading)
                --fadeRemaining;
        }
    }

    typeFadeRemaining = fadeRemaining;
    const bool perSample = driveMoving || anyFade;

    for (size_t ch = 0; ch < upChannels; ++ch)
    {
        auto* data = upBlock.getChannelPointer (ch);
        auto previousX = adaaInput[ch];

        for (size_t i = 0; i < upSamples; ++i)
        {
            const auto d = perSample ? driveCurve[i] : drive;
            const auto gain = perSample ? makeUpCurve[i] : makeUp;
            const auto fade = perSample ? fadeCurve[i] : 0.0f;
            const auto x = (double) (data[i] * d);

            // Eco : la courbe seule, sans ADAA.
            auto y = (float) (eco ? shape (currentType, x) : antialiased (currentType, x, previousX)) * gain;

            if (fade > 0.0f)
            {
                const auto old = (float) (eco ? shape (previousType, x) : antialiased (previousType, x, previousX));
                y += fade * (old * previousMakeUpCurve[i] - y);
            }

            previousX = x;
            data[i] = y;
        }

        adaaInput[ch] = previousX;
    }

    oversampling.processSamplesDown (block);

    // Tone (passe-bas doux) puis suppression de la composante continue créée par le type Tube.
    const auto numChannels = juce::jmin (block.getNumChannels(), toneState.size());
    auto toneCoeff = [this] (float cutoff) { return 1.0f - std::exp (-juce::MathConstants<float>::twoPi * cutoff / (float) sampleRate); };

    const bool toneMoving = toneCutoff.isSmoothing();
    auto a = toneCoeff (toneCutoff.getCurrentValue());

    for (size_t i = 0; i < block.getNumSamples(); ++i)
    {
        if (toneMoving)
            a = toneCoeff (toneCutoff.getNextValue());

        for (size_t ch = 0; ch < numChannels; ++ch)
        {
            auto* data = block.getChannelPointer (ch);

            auto& lp = toneState[ch];
            lp += a * (data[i] - lp);

            const auto y = lp - dcLastIn[ch] + dcCoeff * dcLastOut[ch];
            dcLastIn[ch] = lp;
            dcLastOut[ch] = y;
            data[i] = y;
        }
    }
}
