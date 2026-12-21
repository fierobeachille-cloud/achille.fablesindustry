#include "HyperChorus.h"
#include "../../ui/fables/FablesTheme.h"

#include "../DspUtils.h"
#include "../ParamFormat.h"

namespace
{
    constexpr float maxDelayMs = 40.0f;
    constexpr float maxDepthMs = 8.0f;
    constexpr float maxFeedback = 0.92f;
    constexpr bool feedbackEnabled = false;  // brique « feedback vers flanger » : gardée, pas exposée (hors V1, spec §1)
    constexpr std::array<int, 3> voiceCounts { 2, 4, 6 };
    constexpr float panRateRatio = 0.37f;   // l'auto-pan tourne plus lentement que la modulation

    // Les voix sont placées au centre de l'image à -3 dB (pan à puissance constante) : on compense.
    constexpr float outputCalibration = juce::MathConstants<float>::sqrt2;

    using DspUtils::fastSin2Pi;
    using DspUtils::softClip;

    // Caractère de chaque voix. Les 4 premières sont bien réparties à elles seules,
    // les 4 suivantes viennent se placer entre elles quand on passe à 8 voix.
    constexpr std::array<float, HyperChorus::maxVoices> voicePan         { -1.0f, 1.0f, -0.43f, 0.43f, -0.71f, 0.71f, -0.14f, 0.14f };
    constexpr std::array<float, HyperChorus::maxVoices> voicePhase       { 0.0f, 0.5f, 0.25f, 0.75f, 0.125f, 0.625f, 0.375f, 0.875f };
    constexpr std::array<float, HyperChorus::maxVoices> voiceDelayOffset { -0.05f, 0.12f, -0.24f, 0.3f, 0.2f, -0.15f, 0.05f, -0.32f };
    constexpr std::array<float, HyperChorus::maxVoices> voiceRateOffset  { 0.0f, 0.07f, -0.05f, 0.11f, -0.09f, 0.04f, -0.12f, 0.09f };

}

HyperChorus::HyperChorus()
    : EffectModule ("chorus", "Chorus", Fables::chorus)
{
    // Spec d'Anis §1 : voix, Rate, Depth, Delay, Width, Mix (Low Cut Off). Le mode remplace les réglages Advanced.
    auto mode = [] (float voices, float rate, float depthPercent, float delay, float width, float mix)
    {
        return std::vector<std::pair<juce::String, float>> {
            { "voices", voices }, { "rate", rate }, { "depth", depthPercent }, { "delay", delay }, { "width", width },
            { "mix", mix }, { "lowcut", 20.0f } };
    };

    declareModes ({
        { "Classic", mode (0.0f, 0.35f, 35.0f, 12.0f, 40.0f, 35.0f) },   // doux, naturel : 2 voix
        { "Wide", mode (1.0f, 0.25f, 50.0f, 20.0f, 100.0f, 45.0f) },     // large, G / D décalés : 4 voix
        { "Ensemble", mode (2.0f, 0.65f, 45.0f, 16.0f, 75.0f, 50.0f) },  // dense, organique : 6 voix
    });

    declareMacro ("Amount");
    declareAmountModel();
    declareCategory (ModuleCategory::modulation);

    // Advanced : exactement les 7 contrôles de la spec.
    declareGroup ("Motion", { "rate", "depth", "delay" });
    declareGroup ("Space", { "width", "lowcut", "mix", "output" });
    declareHiddenControls ({ "feedback", "spread", "movement", "highcut", "voices" });
}

void HyperChorus::addModuleParameters (juce::AudioProcessorParameterGroup& group)
{
    addKnob (group, "delay", "Delay", ParamFormat::skewed (6.0f, 35.0f, 15.0f), 12.0f, ParamFormat::ms);
    addKnob (group, "depth", "Depth", 35.0f);
    addKnob (group, "rate", "Rate", ParamFormat::skewed (0.05f, 5.0f, 0.6f), 0.35f, ParamFormat::hz);
    addKnob (group, "width", "Width", 40.0f);
    addKnob (group, "lowcut", "Low cut", ParamFormat::skewed (20.0f, 800.0f, 150.0f), 20.0f,
             [] (float v) { return v <= 20.5f ? juce::String ("Off") : ParamFormat::hz (v); });

    // Anciens réglages : cachés, sans effet sur le son (compatibilité des projets et des presets).
    addKnob (group, "feedback", "Feedback", 0.0f);
    addKnob (group, "spread", "Spread", 70.0f);
    addKnob (group, "movement", "Movement", 0.0f);
    addKnob (group, "highcut", "High cut", ParamFormat::skewed (1000.0f, 20000.0f, 5000.0f), 20000.0f, ParamFormat::hz);
    addChoice (group, "voices", "Voices", { "2 voices", "4 voices", "6 voices" }, 0);
}

void HyperChorus::attachModule (juce::AudioProcessorValueTreeState& apvts)
{
    voicesParam = apvts.getRawParameterValue (paramId ("voices"));
    delayParam = apvts.getRawParameterValue (paramId ("delay"));
    depthParam = apvts.getRawParameterValue (paramId ("depth"));
    rateParam = apvts.getRawParameterValue (paramId ("rate"));
    feedbackParam = apvts.getRawParameterValue (paramId ("feedback"));
    spreadParam = apvts.getRawParameterValue (paramId ("spread"));
    movementParam = apvts.getRawParameterValue (paramId ("movement"));
    lowCutParam = apvts.getRawParameterValue (paramId ("lowcut"));
    highCutParam = apvts.getRawParameterValue (paramId ("highcut"));
    widthParam = apvts.getRawParameterValue (paramId ("width"));
}

void HyperChorus::prepareModule (const juce::dsp::ProcessSpec& spec)
{
    sampleRate = spec.sampleRate;

    // Délai max : Delay le plus long, décalage de voix le plus grand, plus la modulation.
    const auto maxSamples = (maxDelayMs * 1.35f + maxDepthMs + 2.0f) * 0.001f * (float) sampleRate + 8.0f;
    lineSize = juce::nextPowerOfTwo ((int) maxSamples);
    lineMask = lineSize - 1;
    lines.assign ((size_t) (maxVoices * lineSize), 0.0f);

    // Le Delay glisse lentement : changer de réglage donne un léger glissé de hauteur, jamais un clic.
    delayMs.reset (sampleRate, 0.15);
    depth.reset (sampleRate, 0.08);
    feedback.reset (sampleRate, 0.05);
    spread.reset (sampleRate, 0.2);
    movement.reset (sampleRate, 0.1);
    rateHz.reset (sampleRate, 0.15);
    lowCutHz.reset (sampleRate, 0.05);
    highCutHz.reset (sampleRate, 0.05);

    voiceGainCoeff = 1.0f - std::exp (-1.0f / (0.03f * (float) sampleRate));
    voiceFadePerInterval = 1.0f - std::pow (1.0f - voiceGainCoeff, (float) controlInterval);
}

void HyperChorus::resetModule() noexcept
{
    std::fill (lines.begin(), lines.end(), 0.0f);
    writePos = 0;

    const auto activeVoices = voiceCounts[(size_t) juce::jlimit (0, 2, (int) voicesParam->load())];

    for (int v = 0; v < maxVoices; ++v)
    {
        voices[(size_t) v].lfoPhase = 0.0f;
        voices[(size_t) v].panPhase = 0.0f;
        voices[(size_t) v].gain = v < activeVoices ? 1.0f : 0.0f;
        voices[(size_t) v].started = false;
    }

    for (auto* f : { &lowCutFilters[0], &lowCutFilters[1], &highCutFilters[0], &highCutFilters[1] })
        f->reset();

    // Amount (spec §1) : Depth x (0,5 + 0,5 a) ; le Mix effectif est appliqué par EffectModule.
    const auto a = juce::jlimit (0.0f, 1.0f, getAmount());
    delayMs.setCurrentAndTargetValue (delayParam->load());
    depth.setCurrentAndTargetValue (juce::jlimit (0.0f, 1.0f, depthParam->load() * 0.01f * (0.5f + 0.5f * a)));
    feedback.setCurrentAndTargetValue (feedbackEnabled ? feedbackParam->load() * 0.01f * maxFeedback : 0.0f);
    spread.setCurrentAndTargetValue (juce::jlimit (0.0f, 1.0f, widthParam->load() * 0.01f));
    movement.setCurrentAndTargetValue (0.0f);
    rateHz.setCurrentAndTargetValue (rateParam->load());
    lowCutHz.setCurrentAndTargetValue (lowCutParam->load());
    highCutHz.setCurrentAndTargetValue (highCutParam->load());

    lowCutCoeffs = makeCoeffs (lowCutHz.getCurrentValue());
    highCutCoeffs = makeCoeffs (highCutHz.getCurrentValue());
}

HyperChorus::FilterCoeffs HyperChorus::makeCoeffs (float cutoffHz) const noexcept
{
    constexpr float k = juce::MathConstants<float>::sqrt2;
    const auto fc = juce::jmin (cutoffHz, (float) sampleRate * 0.45f);
    const auto g = std::tan (juce::MathConstants<float>::pi * fc / (float) sampleRate);

    FilterCoeffs c;
    c.a1 = 1.0f / (1.0f + g * (g + k));
    c.a2 = g * c.a1;
    c.a3 = g * c.a2;
    return c;
}

// Lecture interpolée (Hermite 4 points) : modulation de hauteur propre, sans grésillement.
float HyperChorus::readLine (const float* line, int position, float delaySamples) const noexcept
{
    auto readPos = (float) position - delaySamples;

    if (readPos < 0.0f)
        readPos += (float) lineSize;

    const auto index = (int) readPos;
    const auto frac = readPos - (float) index;

    const auto x0 = line[(index - 1) & lineMask];
    const auto x1 = line[index & lineMask];
    const auto x2 = line[(index + 1) & lineMask];
    const auto x3 = line[(index + 2) & lineMask];

    const auto c1 = 0.5f * (x2 - x0);
    const auto c2 = x0 - 2.5f * x1 + 2.0f * x2 - 0.5f * x3;
    const auto c3 = 0.5f * (x3 - x0) + 1.5f * (x1 - x2);
    return ((c3 * frac + c2) * frac + c1) * frac + x1;
}

void HyperChorus::processWet (juce::dsp::AudioBlock<float> block) noexcept
{
    constexpr float k = juce::MathConstants<float>::sqrt2;

    const auto activeVoices = voiceCounts[(size_t) juce::jlimit (0, 2, (int) voicesParam->load())];

    // Amount (spec §1) : Depth x (0,5 + 0,5 a). Rate, Delay, Width et Low Cut ne bougent pas avec Amount.
    const auto a = juce::jlimit (0.0f, 1.0f, getAmount());
    delayMs.setTargetValue (delayParam->load());
    depth.setTargetValue (juce::jlimit (0.0f, 1.0f, depthParam->load() * 0.01f * (0.5f + 0.5f * a)));
    feedback.setTargetValue (feedbackEnabled ? feedbackParam->load() * 0.01f * maxFeedback : 0.0f);
    spread.setTargetValue (juce::jlimit (0.0f, 1.0f, widthParam->load() * 0.01f));
    movement.setTargetValue (0.0f);
    rateHz.setTargetValue (rateParam->load());
    lowCutHz.setTargetValue (lowCutParam->load());
    highCutHz.setTargetValue (highCutParam->load());

    auto* left = block.getChannelPointer (0);
    auto* right = block.getNumChannels() > 1 ? block.getChannelPointer (1) : nullptr;
    const auto numSamples = (int) block.getNumSamples();

    const auto msToSamples = (float) sampleRate * 0.001f;
    const auto secondsPerSample = 1.0f / (float) sampleRate;

    // Calcul à fréquence de contrôle : réglages, LFO, auto-pan et racines carrées une fois par tranche de
    // 16 échantillons ; le retard et les gains de chaque voix sont interpolés linéairement dans la tranche
    // (un LFO de 8 Hz bouge de 1 % de période en 16 échantillons : inaudible). Par échantillon et par voix,
    // il ne reste que la lecture Hermite, l'écriture (feedback) et le mélange.
    for (int start = 0; start < numSamples; start += controlInterval)
    {
        const auto length = juce::jmin (controlInterval, numSamples - start);
        const auto* inLeft = left + start;
        const auto* inRight = right != nullptr ? right + start : inLeft;

        const auto delayNow = delayMs.skip (length);
        const auto depthNow = depth.skip (length);
        const auto depthCurve = depthNow * std::sqrt (depthNow);
        const auto feedbackNow = feedback.skip (length);
        const auto spreadNow = spread.skip (length);
        const auto movementNow = movement.skip (length);
        const auto phaseStep = rateHz.skip (length) * secondsPerSample * (float) length;
        const auto voiceFade = length == controlInterval ? voiceFadePerInterval
                                                         : 1.0f - std::pow (1.0f - voiceGainCoeff, (float) length);

        std::array<float, controlInterval> sumL {}, sumR {};
        float power = 0.0f;

        for (int v = 0; v < maxVoices; ++v)
        {
            auto& voice = voices[(size_t) v];
            auto* line = lines.data() + v * lineSize;

            const auto target = v < activeVoices ? 1.0f : 0.0f;
            voice.gain += voiceFade * (target - voice.gain);

            // Chaque voix écoute l'entrée depuis sa place dans l'image stéréo.
            const auto pan = voicePan[(size_t) v] * spreadNow;
            const auto inGainL = 0.5f * (1.0f - pan);
            const auto inGainR = 0.5f * (1.0f + pan);

            // Voix éteinte : la ligne reste alimentée pour revenir sans trou.
            if (target == 0.0f && voice.gain < 1.0e-4f)
            {
                voice.gain = 0.0f;
                voice.started = false;

                for (int i = 0; i < length; ++i)
                    line[(writePos + i) & lineMask] = inGainL * inLeft[i] + inGainR * inRight[i];

                continue;
            }

            // Chaque voix tourne à une vitesse légèrement différente (plus l'écart est grand, plus c'est vivant).
            // Même à Spread 0, un petit écart évite que les voix figent un filtrage en peigne.
            const auto voiceStep = phaseStep * (1.0f + 0.6f * voiceRateOffset[(size_t) v]);
            DspUtils::advancePhase (voice.lfoPhase, voiceStep);
            DspUtils::advancePhase (voice.panPhase, voiceStep * panRateRatio);

            // Retard et gains visés en fin de tranche.
            const auto baseMs = delayNow * (1.0f + voiceDelayOffset[(size_t) v]);
            const auto amplitudeMs = depthCurve * juce::jmin (0.85f * baseMs, maxDepthMs);
            const auto lfo = fastSin2Pi (voice.lfoPhase + voicePhase[(size_t) v]);
            const auto delayEnd = juce::jmax (3.0f, (baseMs + amplitudeMs * lfo) * msToSamples);

            // Auto-pan : la voix se balade autour de sa place (pan à puissance constante).
            const auto movingPan = juce::jlimit (-1.0f, 1.0f, pan + movementNow * fastSin2Pi (voice.panPhase + 0.5f * voicePhase[(size_t) v] + 0.25f));
            const auto gainLEnd = voice.gain * std::sqrt (0.5f * (1.0f - movingPan));
            const auto gainREnd = voice.gain * std::sqrt (0.5f * (1.0f + movingPan));

            if (! voice.started)
            {
                voice.delay = delayEnd;
                voice.gainL = gainLEnd;
                voice.gainR = gainREnd;
                voice.started = true;
            }

            const auto toPerSample = 1.0f / (float) length;
            const auto delayStep = (delayEnd - voice.delay) * toPerSample;
            const auto gainLStep = (gainLEnd - voice.gainL) * toPerSample;
            const auto gainRStep = (gainREnd - voice.gainR) * toPerSample;
            auto delaySamples = voice.delay, gainL = voice.gainL, gainR = voice.gainR;

            for (int i = 0; i < length; ++i)
            {
                delaySamples += delayStep;
                gainL += gainLStep;
                gainR += gainRStep;

                const auto position = (writePos + i) & lineMask;
                const auto y = readLine (line, position, delaySamples);
                const auto in = inGainL * inLeft[i] + inGainR * inRight[i];
                line[position] = feedbackNow > 0.0f ? in + feedbackNow * softClip (y) : in;

                sumL[(size_t) i] += y * gainL;
                sumR[(size_t) i] += y * gainR;
            }

            voice.delay = delayEnd;
            voice.gainL = gainLEnd;
            voice.gainR = gainREnd;
            power += voice.gain * voice.gain;
        }

        writePos = (writePos + length) & lineMask;

        // Niveau constant quel que soit le nombre de voix. Avec un Delay court, les voix se ressemblent
        // et s'additionnent plus fort : on les baisse. Le feedback ajoute de l'énergie : on la reprend.
        const auto shortness = juce::jlimit (0.0f, 1.0f, (8.0f - delayNow) / 5.5f);
        const auto norm = outputCalibration * (1.0f - 0.2f * shortness) * (1.0f - 0.2f * feedbackNow)
                        / std::sqrt (juce::jmax (1.0f, power));

        // Low cut puis High cut sur le signal traité (coefficients mis à jour par tranche).
        if (lowCutHz.isSmoothing())
            lowCutCoeffs = makeCoeffs (lowCutHz.skip (length));


        // Low Cut sur le wet seul ; Off (20 Hz, immobile) = filtre non traversé, donc transparent.
        const bool lowCutActive = lowCutHz.isSmoothing() || lowCutHz.getCurrentValue() > 20.5f;

        for (int i = 0; i < length; ++i)
        {
            float low = 0.0f;
            auto outL = sumL[(size_t) i] * norm;
            auto outR = sumR[(size_t) i] * norm;

            if (lowCutActive)
            {
                outL = lowCutFilters[0].process (outL, lowCutCoeffs.a1, lowCutCoeffs.a2, lowCutCoeffs.a3, k, low);
                outR = lowCutFilters[1].process (outR, lowCutCoeffs.a1, lowCutCoeffs.a2, lowCutCoeffs.a3, k, low);
            }

            if (right != nullptr)
            {
                left[start + i] = outL;
                right[start + i] = outR;
            }
            else
            {
                left[start + i] = (outL + outR) * juce::MathConstants<float>::sqrt2 * 0.5f;
            }
        }
    }
}
