#include "Delay.h"
#include "../../ui/fables/FablesTheme.h"

#include "../DspUtils.h"
#include "../ParamFormat.h"

namespace
{
    constexpr float feedbackScale = 0.0095f;   // Feedback 90 % -> 0,855 (même échelle qu'avant : presets inchangés)
    constexpr double fadeSeconds = 0.06;       // Clean : fondu entre l'ancienne et la nouvelle lecture
    constexpr double glideSeconds = 0.2;       // Vintage : constante de temps du glissement
    constexpr double maxSpreadSeconds = 0.010; // Stereo Spread 100 % : la ligne droite est en retard de 10 ms
    constexpr double maxWowSeconds = 0.003;    // wow de ± 3 ms à 0,55 Hz et flutter de ± 0,12 ms à 7 Hz, dosés par Vintage
    constexpr double maxFlutterSeconds = 0.00012;
    constexpr float wowHz = 0.55f, flutterHz = 7.0f;
    constexpr float vintageWobble = 0.2f;      // wow / flutter très subtil (spec : propre au mode, pas de réglage)
    constexpr float vintageDrive = 0.25f;      // légère saturation des répétitions
    constexpr float lowCutOffHz = 20.5f;       // Low Cut au minimum = Off (filtre non traversé)
    constexpr float highCutOffHz = 19990.0f;   // High Cut au maximum = Off

    // Durées des divisions en noires : 1/32, 1/16, 1/8, 1/4, 1/2, 1/1. T (x 2/3) et D (x 1,5) s'y appliquent.
    constexpr std::array<double, 6> beats { 0.125, 0.25, 0.5, 1.0, 2.0, 4.0 };

    juce::String cutLabel (float hz, bool low)
    {
        if (low ? hz <= lowCutOffHz : hz >= highCutOffHz)
            return "Off";

        return ParamFormat::hz (hz);
    }
}

Delay::Delay()
    : EffectModule ("delay", "Delay", Fables::delay)
{
    // Spec d'Anis §5 : Time (division, T, D), Feedback, Low Cut, High Cut, Mix. L'état spatial et le Ducking ne
    // dépendent pas du mode (« Vintage + Ping Pong » possible).
    auto mode = [] (float division, float dotted, float feedback, float lowcut, float highcut, float mix)
    {
        return std::vector<std::pair<juce::String, float>> {
            { "division", division }, { "triplet", 0.0f }, { "dotted", dotted }, { "feedback", feedback },
            { "lowcut", lowcut }, { "highcut", highcut }, { "mix", mix } };
    };

    declareModes ({
        { "Clean", mode (3.0f, 0.0f, 32.0f, 20.0f, 20000.0f, 35.0f) },     // 1/4, filtres Off
        { "Vintage", mode (2.0f, 1.0f, 55.0f, 140.0f, 5500.0f, 38.0f) },  // 1/8 pointée
    });

    declareMacro ("Amount");
    declareAmountModel();
    declareMainChoice ("division", 1, { 1, 2, 3, 4, 5 });
    declareMainButton ("space", "STEREO", "Mono, Stereo or Ping Pong: click to go to the next one", MainButtonKind::cycle);
    declareMainButton ("ducking", "DUCK", "Ducking: the echoes step back while you play, and come back in the gaps",
                       MainButtonKind::toggle);
    declareCategory (ModuleCategory::space, false);

    declareGroup ("Time", { "division" });
    declareGroup ("Repeats", { "feedback", "lowcut", "highcut" });
    declareGroup ("Space", { "space", "width", "duck", "mix", "output" });
    declareHiddenControls ({ "time", "glide", "drive", "wobble", "stereo" });
}

juce::StringArray Delay::divisionNames()
{
    return { "1/32", "1/16", "1/8", "1/4", "1/2", "1/1" };
}

double Delay::divisionBeats (int division) noexcept
{
    return beats[(size_t) juce::jlimit (0, (int) beats.size() - 1, division)];
}

void Delay::addModuleParameters (juce::AudioProcessorParameterGroup& group)
{
    addChoice (group, "division", "Time", divisionNames(), 3);
    addSwitch (group, "triplet", "Triplet", false);
    attachToggleToLastControl ("triplet", "T", "Triplet: the echo time is 2/3 of the division (1/8 + T = 1/8T)");
    addSwitch (group, "dotted", "Dotted", false);
    attachToggleToLastControl ("dotted", "D", "Dotted: the echo time is 1.5 x the division (1/8 + D = 1/8D)");
    addKnob (group, "feedback", "Feedback", juce::NormalisableRange<float> (0.0f, 90.0f, 0.1f), 32.0f,
             [] (float v) { return juce::String (juce::roundToInt (v)) + "%"; });
    addKnob (group, "lowcut", "Low cut", ParamFormat::skewed (20.0f, 1000.0f, 150.0f), 20.0f,
             [] (float v) { return cutLabel (v, true); });
    addKnob (group, "highcut", "High cut", ParamFormat::skewed (1000.0f, 20000.0f, 5000.0f), 20000.0f,
             [] (float v) { return cutLabel (v, false); });
    addChoice (group, "space", "Space", { "Mono", "Stereo", "Ping Pong" }, 1);
    addKnob (group, "width", "Stereo spread", 40.0f);
    addSwitch (group, "ducking", "Ducking", false);
    addKnob (group, "duck", "Ducking amount", 30.0f);

    // Anciens réglages : cachés, sans effet sur le son (compatibilité des projets).
    addKnob (group, "time", "Free time", ParamFormat::skewed (10.0f, 2000.0f, 300.0f), 350.0f, ParamFormat::ms);
    addKnob (group, "drive", "Drive", 0.0f);
    addKnob (group, "wobble", "Wobble", 0.0f);
    addChoice (group, "stereo", "Stereo", { "Stereo", "Ping-Pong" }, 0);
    addChoice (group, "glide", "Time change", { "Fade", "Glide" }, 0);
}

void Delay::attachModule (juce::AudioProcessorValueTreeState& apvts)
{
    auto raw = [&] (const char* suffix) { return apvts.getRawParameterValue (paramId (suffix)); };
    modeParam = raw ("mode");
    divisionParam = raw ("division");
    tripletParam = raw ("triplet");
    dottedParam = raw ("dotted");
    feedbackParam = raw ("feedback");
    spaceParam = raw ("space");
    spreadParam = raw ("width");
    lowCutParam = raw ("lowcut");
    highCutParam = raw ("highcut");
    duckingParam = raw ("ducking");
    duckParam = raw ("duck");
}

void Delay::setTransport (const TransportInfo& newTransport) noexcept
{
    transport = newTransport;

    // Tempo indisponible (standalone, hôte arrêté sans tempo) : on garde le dernier tempo valide.
    if (newTransport.bpm > 1.0)
        lastBpm = juce::jlimit (20.0, 400.0, newTransport.bpm);
}

void Delay::prepareModule (const juce::dsp::ProcessSpec& spec)
{
    sampleRate = spec.sampleRate;
    const auto extra = maxSpreadSeconds + maxWowSeconds + maxFlutterSeconds + 0.002;
    line.prepare ((int) juce::jlimit ((juce::uint32) 1, (juce::uint32) 2, spec.numChannels),
                  (int) std::ceil ((maxDelaySeconds + extra) * sampleRate) + 16);

    feedback.reset (sampleRate, 0.05);
    spread.reset (sampleRate, 0.1);
    pingPongAmount.reset (sampleRate, 0.08);  // changement d'état spatial : fondu, la queue continue
    monoAmount.reset (sampleRate, 0.08);
    vintageAmount.reset (sampleRate, 0.1);
    duckAmount.reset (sampleRate, 0.1);
    lowCutHz.reset (sampleRate, 0.05);
    highCutHz.reset (sampleRate, 0.05);

    fadeStep = 1.0 / (fadeSeconds * sampleRate);
    glideCoeff = 1.0 - std::exp (-1.0 / (glideSeconds * sampleRate));
    envAttack = 1.0f - std::exp (-1.0f / (0.005f * (float) sampleRate));
    envRelease = 1.0f - std::exp (-1.0f / (0.25f * (float) sampleRate));
}

bool Delay::isVintage() const noexcept
{
    return modeParam != nullptr && modeParam->load() >= 0.5f;
}

double Delay::targetDelaySamples() const noexcept
{
    auto beatsOfDivision = divisionBeats ((int) divisionParam->load());

    if (tripletParam->load() >= 0.5f)
        beatsOfDivision *= 2.0 / 3.0;

    if (dottedParam->load() >= 0.5f)
        beatsOfDivision *= 1.5;

    const auto bpm = transport.bpm > 1.0 ? juce::jlimit (20.0, 400.0, transport.bpm) : lastBpm;
    auto seconds = beatsOfDivision * 60.0 / bpm;

    // Trop long pour la ligne (12 s) : moitié, puis moitié... le temps reste sur la grille.
    while (seconds > maxDelaySeconds)
        seconds *= 0.5;

    return juce::jmax (0.001, seconds) * sampleRate;
}

float Delay::feedbackTarget() const noexcept
{
    // Amount (spec §5) : Feedback x (0,75 + 0,25 a).
    const auto a = juce::jlimit (0.0f, 1.0f, getAmount());
    return juce::jlimit (0.0f, 90.0f, feedbackParam->load()) * feedbackScale * (0.75f + 0.25f * a);
}

void Delay::resetModule() noexcept
{
    line.reset();
    currentDelay = nextDelay = targetDelaySamples();
    fading = false;
    fadePosition = 0.0;

    const auto space = juce::roundToInt (spaceParam->load());
    feedback.setCurrentAndTargetValue (feedbackTarget());
    spread.setCurrentAndTargetValue (spreadParam->load() * 0.01f);
    pingPongAmount.setCurrentAndTargetValue (space == 2 ? 1.0f : 0.0f);
    monoAmount.setCurrentAndTargetValue (space == 0 ? 1.0f : 0.0f);
    vintageAmount.setCurrentAndTargetValue (isVintage() ? 1.0f : 0.0f);
    duckAmount.setCurrentAndTargetValue (duckingParam->load() >= 0.5f ? duckParam->load() * 0.01f : 0.0f);
    lowCutHz.setCurrentAndTargetValue (lowCutParam->load());
    highCutHz.setCurrentAndTargetValue (highCutParam->load());
    lowCutCoeffs = Svf::coeffs (lowCutHz.getCurrentValue(), sampleRate);
    highCutCoeffs = Svf::coeffs (highCutHz.getCurrentValue(), sampleRate);

    for (auto* f : { &lowCut[0], &lowCut[1], &highCut[0], &highCut[1] })
        f->reset();

    wowPhase = flutterPhase = 0.0f;
    envelope = 0.0f;
}

void Delay::processWet (juce::dsp::AudioBlock<float> block) noexcept
{
    using DspUtils::fastSin2Pi;

    const auto numChannels = juce::jmin ((int) block.getNumChannels(), line.getNumChannels(), 2);
    const auto numSamples = (int) block.getNumSamples();

    // États lissés : un changement d'état spatial, de couleur ou de Ducking ne fait jamais sauter la lecture.
    const auto space = juce::roundToInt (spaceParam->load());
    pingPongAmount.setTargetValue (numChannels == 2 && space == 2 ? 1.0f : 0.0f);
    monoAmount.setTargetValue (numChannels == 2 && space == 0 ? 1.0f : 0.0f);
    vintageAmount.setTargetValue (isVintage() ? 1.0f : 0.0f);
    duckAmount.setTargetValue (duckingParam->load() >= 0.5f ? duckParam->load() * 0.01f : 0.0f);
    const bool glide = isVintage();

    const auto maxSpread = maxSpreadSeconds * sampleRate;
    const auto wowScale = (float) (maxWowSeconds * sampleRate) * vintageWobble;
    const auto flutterScale = (float) (maxFlutterSeconds * sampleRate) * vintageWobble;
    const auto wowStep = wowHz / (float) sampleRate;
    const auto flutterStep = flutterHz / (float) sampleRate;
    const auto target = targetDelaySamples();

    feedback.setTargetValue (feedbackTarget());
    spread.setTargetValue (spreadParam->load() * 0.01f);
    lowCutHz.setTargetValue (lowCutParam->load());
    highCutHz.setTargetValue (highCutParam->load());

    // Off = filtre non traversé (transparent) ; il se rallume au bord de sa plage, sans saut.
    const bool lowCutActive = lowCutHz.isSmoothing() || lowCutHz.getCurrentValue() > lowCutOffHz;
    const bool highCutActive = highCutHz.isSmoothing() || highCutHz.getCurrentValue() < highCutOffHz;

    for (int i = 0; i < numSamples; ++i)
    {
        if (i % controlInterval == 0 && (lowCutHz.isSmoothing() || highCutHz.isSmoothing()))
        {
            lowCutCoeffs = Svf::coeffs (lowCutHz.skip (controlInterval), sampleRate);
            highCutCoeffs = Svf::coeffs (highCutHz.skip (controlInterval), sampleRate);
        }

        // Temps de lecture : Vintage glisse (comme une bande), Clean fait un fondu (la hauteur ne bouge pas).
        if (glide)
        {
            if (fading)
            {
                fading = false;
                currentDelay = nextDelay;
            }

            currentDelay += glideCoeff * (target - currentDelay);
        }
        else
        {
            if (fading)
            {
                fadePosition += fadeStep;

                if (fadePosition >= 1.0)
                {
                    fading = false;
                    currentDelay = nextDelay;
                }
            }

            if (! fading && std::abs (target - currentDelay) > 0.5)
            {
                nextDelay = target;
                fadePosition = 0.0;
                fading = true;
            }
        }

        const auto fb = feedback.getNextValue();
        const auto pp = numChannels == 2 ? pingPongAmount.getNextValue() : 0.0f;
        const auto mono = numChannels == 2 ? monoAmount.getNextValue() : 0.0f;
        const auto vintage = vintageAmount.getNextValue();
        const auto wowDepth = vintage * wowScale, flutterDepth = vintage * flutterScale;
        const auto duck = duckAmount.getNextValue();
        const auto s = spread.getNextValue();
        const auto d = vintage * vintageDrive;
        DspUtils::advancePhase (wowPhase, wowStep);
        DspUtils::advancePhase (flutterPhase, flutterStep);

        float in[2] {}, echo[2] {};

        for (int c = 0; c < numChannels; ++c)
            in[c] = block.getChannelPointer ((size_t) c)[i];

        // Mono : les deux lignes reçoivent la moyenne G / D (niveau normalisé, pas de +6 dB).
        if (mono > 0.0f)
        {
            const auto mid = 0.5f * (in[0] + in[1]);

            for (int c = 0; c < 2; ++c)
                in[c] += mono * (mid - in[c]);
        }

        // Fondu à puissance constante (les deux lectures ne sont pas corrélées) : cos / sin d'un quart de tour.
        const auto fadeTurns = 0.25f * (float) fadePosition;
        const auto oldGain = fading ? fastSin2Pi (fadeTurns + 0.25f) : 1.0f;
        const auto newGain = fading ? fastSin2Pi (fadeTurns) : 0.0f;

        // Stereo Spread : seulement en Stereo (neutre en Mono et en Ping Pong).
        const auto spreadNow = (1.0f - pp) * (1.0f - mono) * s;

        for (int c = 0; c < numChannels; ++c)
        {
            const auto wobble = wowDepth * fastSin2Pi (wowPhase + 0.25f * (float) c)
                              + flutterDepth * fastSin2Pi (flutterPhase + 0.37f * (float) c);
            const auto offset = (c == 1 ? (double) spreadNow * maxSpread : 0.0) + (double) wobble;
            auto read = [&] (double base) { return line.readHermite (c, juce::jmax (CaptureBuffer::minimumHermiteDelay, base + offset)); };

            echo[c] = oldGain * read (currentDelay);

            if (fading)
                echo[c] += newGain * read (nextDelay);
        }

        // Ducking : suivi de niveau de l'entrée d'origine (attaque 5 ms, retour 250 ms), après la boucle.
        const auto level = juce::jmax (std::abs (in[0]), std::abs (in[1]));
        envelope += (level > envelope ? envAttack : envRelease) * (level - envelope);
        const auto duckGain = 1.0f / (1.0f + duck * 8.0f * envelope);

        // Ce qui entre dans les lignes : Ping Pong = l'entrée (mono) part à gauche, chaque écho passe de l'autre côté.
        float feed[2] {};

        for (int c = 0; c < numChannels; ++c)
            feed[c] = in[c] + fb * echo[c];

        if (pp > 0.0f)
        {
            const float pingPongFeed[2] { 0.5f * (in[0] + in[1]) + fb * echo[1], fb * echo[0] };

            for (int c = 0; c < 2; ++c)
                feed[c] += pp * (pingPongFeed[c] - feed[c]);
        }

        // Couleur des répétitions (à chaque recirculation) : passe-bas, passe-haut, puis, en Vintage, saturation à gain
        // unité (n'amplifie jamais).
        const auto driveGain = 1.0f + 4.0f * d;

        for (int c = 0; c < numChannels; ++c)
        {
            auto x = feed[c];

            if (highCutActive)
                x = highCut[(size_t) c].lowPass (x, highCutCoeffs);

            if (lowCutActive)
                x = lowCut[(size_t) c].highPass (x, lowCutCoeffs);

            if (d > 0.0f)
                x += d * (DspUtils::softClip (x * driveGain) / driveGain - x);

            line.write (c, x);
        }

        line.advance();

        // Sortie. Mono : les échos au centre ; Ping Pong : chaque écho reste de son côté.
        float out[2] { echo[0], echo[1] };

        if (mono > 0.0f)
        {
            const auto mid = 0.5f * (echo[0] + echo[1]);

            for (int c = 0; c < 2; ++c)
                out[c] += mono * (mid - out[c]);
        }

        for (int c = 0; c < numChannels; ++c)
            block.getChannelPointer ((size_t) c)[i] = out[c] * duckGain;
    }
}
