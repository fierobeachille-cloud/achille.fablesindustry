#include "Delay.h"
#include "../../ui/fables/FablesTheme.h"

#include "../DspUtils.h"
#include "../ParamFormat.h"

namespace
{
    constexpr float feedbackScale = 0.0095f;   // Feedback 90 % -> 0,855 (même échelle qu'avant : presets inchangés)
    constexpr double fadeSeconds = 0.06;       // Clean : fondu entre l'ancienne et la nouvelle lecture
    // Vintage : le temps glisse vers sa cible en accélérant et en freinant en douceur, à 0,45 au plus (la hauteur bouge d'une
    // quinte environ). Avant la v0.11, il partait d'un coup et la lecture pouvait reculer : un clic. Au-delà de 0,6 s de
    // chemin, un fondu : un glissé durerait trop longtemps.
    constexpr double glideRate = 8.0;          // vitesse demandée : 8 x la distance par seconde
    constexpr double glideMaxSpeed = 0.45;
    constexpr double glideAccelSeconds = 0.025;
    constexpr double glideMaxSeconds = 0.6;
    constexpr double maxSpreadSeconds = 0.010; // Stereo Spread 100 % : la ligne droite est en retard de 10 ms
    constexpr double maxWowSeconds = 0.003;    // wow de ± 3 ms à 0,55 Hz et flutter de ± 0,12 ms à 7 Hz, dosés par Vintage
    constexpr double maxFlutterSeconds = 0.00012;
    constexpr float wowHz = 0.55f, flutterHz = 7.0f;
    constexpr float vintageWobble = 0.2f;      // wow / flutter très subtil (spec : propre au mode, pas de réglage)
    constexpr float vintageDrive = 0.25f;      // légère saturation des répétitions
    constexpr float tapeWobble = 0.65f;        // Reel : bande plus usée
    constexpr double maxDriftSeconds = 0.0012; // Reel : dérive lente au hasard
    constexpr std::array<double, 4> diffuserMs { 7.1, 11.3, 17.1, 23.7 };  // Diffuse (droite : 7 % plus long)
    constexpr float diffuserGain = 0.62f;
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
        // v0.11, repris d'Ekoz. Ajoutés à la fin : les projets et presets existants gardent leur mode.
        { "Reel", mode (2.0f, 0.0f, 45.0f, 160.0f, 6500.0f, 40.0f) },      // trois têtes : 1/8, 1/4, 1/4 pointée
        { "BBD", mode (2.0f, 1.0f, 60.0f, 90.0f, 20000.0f, 38.0f) },       // l'aigu suit le temps
        { "Diffuse", mode (3.0f, 0.0f, 62.0f, 180.0f, 9000.0f, 42.0f) },   // nuage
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
    const auto extra = maxSpreadSeconds + maxWowSeconds + maxFlutterSeconds + maxDriftSeconds + 0.002;
    line.prepare ((int) juce::jlimit ((juce::uint32) 1, (juce::uint32) 2, spec.numChannels),
                  (int) std::ceil ((maxDelaySeconds + extra) * sampleRate) + 16);

    feedback.reset (sampleRate, 0.05);
    spread.reset (sampleRate, 0.1);
    pingPongAmount.reset (sampleRate, 0.08);  // changement d'état spatial : fondu, la queue continue
    monoAmount.reset (sampleRate, 0.08);
    for (auto* s : { &vintageAmount, &wearAmount, &headsAmount, &bbdAmount, &diffuseAmount })
        s->reset (sampleRate, 0.1);

    for (int c = 0; c < 2; ++c)
        for (size_t k = 0; k < diffuserMs.size(); ++k)
            diffusers[(size_t) c][k].data.assign ((size_t) juce::jmax (1.0, diffuserMs[k] * 0.001 * (c == 1 ? 1.07 : 1.0) * sampleRate), 0.0f);

    duckAmount.reset (sampleRate, 0.1);
    lowCutHz.reset (sampleRate, 0.05);
    highCutHz.reset (sampleRate, 0.05);

    fadeStep = 1.0 / (fadeSeconds * sampleRate);
    glideSmoothing = 1.0 - std::exp (-1.0 / (glideAccelSeconds * sampleRate));
    envAttack = 1.0f - std::exp (-1.0f / (0.005f * (float) sampleRate));
    envRelease = 1.0f - std::exp (-1.0f / (0.25f * (float) sampleRate));
}

// Temps pour que les échos tombent à -80 dB : un tour de boucle (3T en Reel) par répétition. Avant la v0.11 : 10 s fixes, trop
// court pour un écho lent et long, coupé net à l'export.
double Delay::getTailSeconds() const noexcept
{
    if (modeParam == nullptr)
        return 10.0;

    const auto c = colour();
    const auto loop = targetDelaySamples() / sampleRate * (c == tape ? 3.0 : 1.0);
    const auto g = juce::jlimit (0.001, 0.95, (double) feedbackTarget());
    const auto repeats = std::log (1.0e-4) / std::log (g);
    return juce::jlimit (10.0, 60.0, loop * (repeats + 1.0) + (c == diffuse ? 2.0 : 0.0));
}

Delay::Colour Delay::colour() const noexcept
{
    return (Colour) juce::jlimit (0, 4, juce::roundToInt (modeParam->load()));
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
    // Reel lit aussi à 2T et 3T.
    const auto longest = colour() == tape ? maxDelaySeconds / 3.0 : maxDelaySeconds;

    while (seconds > longest)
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
    glideVelocity = 0.0;

    const auto space = juce::roundToInt (spaceParam->load());
    feedback.setCurrentAndTargetValue (feedbackTarget());
    spread.setCurrentAndTargetValue (spreadParam->load() * 0.01f);
    pingPongAmount.setCurrentAndTargetValue (space == 2 ? 1.0f : 0.0f);
    monoAmount.setCurrentAndTargetValue (space == 0 ? 1.0f : 0.0f);
    const auto c = colour();
    vintageAmount.setCurrentAndTargetValue (c != clean ? 1.0f : 0.0f);
    wearAmount.setCurrentAndTargetValue (c == tape ? 1.0f : 0.0f);
    headsAmount.setCurrentAndTargetValue (c == tape ? 1.0f : 0.0f);
    bbdAmount.setCurrentAndTargetValue (c == bbd ? 1.0f : 0.0f);
    diffuseAmount.setCurrentAndTargetValue (c == diffuse ? 1.0f : 0.0f);
    duckAmount.setCurrentAndTargetValue (duckingParam->load() >= 0.5f ? duckParam->load() * 0.01f : 0.0f);
    lowCutHz.setCurrentAndTargetValue (lowCutParam->load());
    highCutHz.setCurrentAndTargetValue (highCutParam->load());
    lowCutCoeffs = Svf::coeffs (lowCutHz.getCurrentValue(), sampleRate);
    highCutCoeffs = Svf::coeffs (highCutHz.getCurrentValue(), sampleRate);

    for (auto* f : { &lowCut[0], &lowCut[1], &highCut[0], &highCut[1] })
        f->reset();

    for (auto& channel : diffusers)
        for (auto& ap : channel)
        {
            std::fill (ap.data.begin(), ap.data.end(), 0.0f);
            ap.pos = 0;
        }

    bbdLowPass = {};
    drift = driftTarget = 0.0f;
    driftCounter = 0;
    driftSeed = 1;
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
    const auto colourNow = colour();
    vintageAmount.setTargetValue (colourNow != clean ? 1.0f : 0.0f);
    wearAmount.setTargetValue (colourNow == tape ? 1.0f : 0.0f);
    headsAmount.setTargetValue (colourNow == tape ? 1.0f : 0.0f);
    bbdAmount.setTargetValue (colourNow == bbd ? 1.0f : 0.0f);
    diffuseAmount.setTargetValue (colourNow == diffuse ? 1.0f : 0.0f);
    duckAmount.setTargetValue (duckingParam->load() >= 0.5f ? duckParam->load() * 0.01f : 0.0f);
    const bool glide = colourNow != clean;

    const auto maxSpread = maxSpreadSeconds * sampleRate;
    const auto wowScale = (float) (maxWowSeconds * sampleRate);
    const auto driftScale = (float) (maxDriftSeconds * sampleRate);
    const auto flutterScale = (float) (maxFlutterSeconds * sampleRate);
    const auto wowStep = wowHz / (float) sampleRate;
    const auto flutterStep = flutterHz / (float) sampleRate;
    const auto target = targetDelaySamples();
    const auto glideStep = glideRate / sampleRate;
    const auto driftStep = 1.0f / (0.3f * (float) sampleRate);

    // BBD : la bande passante suit le temps (l'horloge de la puce ralentit), 9 kHz à 250 ms, 2,2 kHz au plus bas.
    const auto bbdHz = juce::jlimit (2200.0, 9000.0, 9000.0 * std::sqrt (0.25 * sampleRate / target));
    const auto bbdCoeff = 1.0f - (float) std::exp (-juce::MathConstants<double>::twoPi * bbdHz / sampleRate);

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

        // Temps de lecture : les couleurs analogiques glissent (comme une bande), Clean fait un fondu (hauteur fixe).
        if (glide && ! fading && std::abs (target - currentDelay) < glideMaxSeconds * sampleRate)
        {
            const auto wanted = juce::jlimit (-glideMaxSpeed, glideMaxSpeed, glideStep * (target - currentDelay));
            glideVelocity += glideSmoothing * (wanted - glideVelocity);
            currentDelay += glideVelocity;
        }
        else
        {
            glideVelocity = 0.0;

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
        const auto wear = wearAmount.getNextValue();
        const auto heads = headsAmount.getNextValue();
        const auto bbdNow = bbdAmount.getNextValue();
        const auto diffuseNow = diffuseAmount.getNextValue();
        const auto wobbleAmount = vintage * (vintageWobble + (tapeWobble - vintageWobble) * wear);
        const auto wowDepth = wobbleAmount * wowScale, flutterDepth = wobbleAmount * flutterScale;

        if (wear > 0.0f)
        {
            if (--driftCounter <= 0)
            {
                driftSeed = driftSeed * 1664525u + 1013904223u;
                driftTarget = (float) (driftSeed >> 8) / 8388608.0f - 1.0f;
                driftCounter = (int) (0.35 * sampleRate);
            }

            drift += driftStep * (driftTarget - drift);
        }

        const auto duck = duckAmount.getNextValue();
        const auto s = spread.getNextValue();
        const auto d = vintage * vintageDrive * (1.0f + wear);
        DspUtils::advancePhase (wowPhase, wowStep);
        DspUtils::advancePhase (flutterPhase, flutterStep);

        float in[2] {}, echo[2] {}, loop[2] {};  // loop : ce qui repart dans la boucle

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
            const auto offset = (c == 1 ? (double) spreadNow * maxSpread : 0.0) + (double) (wobble + wear * driftScale * drift);
            auto tap = [&] (double base) { return line.readHermite (c, juce::jmax (CaptureBuffer::minimumHermiteDelay, base + offset)); };

            // Reel : on entend les trois têtes (T, 2T, 3T) ; seule la troisième nourrit la boucle (gain 1 : stable).
            // Le fondu entre une et trois têtes se fait en changeant de mode (headsAmount).
            auto read = [&] (double base, float gain)
            {
                const auto first = tap (base);

                if (heads <= 0.0f)
                {
                    echo[c] += gain * first;
                    loop[c] += gain * first;
                    return;
                }

                const auto limit = maxDelaySeconds * sampleRate;
                const auto second = tap (juce::jmin (limit, 2.0 * base)), third = tap (juce::jmin (limit, 3.0 * base));
                echo[c] += gain * (first + heads * (0.62f * (first + 0.85f * second + 0.7f * third) - first));
                loop[c] += gain * (first + heads * (third - first));
            };

            read (currentDelay, oldGain);

            if (fading)
                read (nextDelay, newGain);
        }

        // Ducking : suivi de niveau de l'entrée d'origine (attaque 5 ms, retour 250 ms), après la boucle.
        const auto level = juce::jmax (std::abs (in[0]), std::abs (in[1]));
        envelope += (level > envelope ? envAttack : envRelease) * (level - envelope);
        const auto duckGain = 1.0f / (1.0f + duck * 8.0f * envelope);

        // Ce qui entre dans les lignes : Ping Pong = l'entrée (mono) part à gauche, chaque écho passe de l'autre côté.
        float feed[2] {};

        for (int c = 0; c < numChannels; ++c)
            feed[c] = in[c] + fb * loop[c];

        if (pp > 0.0f)
        {
            const float pingPongFeed[2] { 0.5f * (in[0] + in[1]) + fb * loop[1], fb * loop[0] };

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

            if (bbdNow > 0.0f)
            {
                auto& lp = bbdLowPass[(size_t) c];
                lp[0] += bbdCoeff * (x - lp[0]);
                lp[1] += bbdCoeff * (lp[0] - lp[1]);
                x += bbdNow * (lp[1] - x);
            }

            if (diffuseNow > 0.0f)
            {
                auto spreadOut = x;

                for (auto& ap : diffusers[(size_t) c])
                    spreadOut = ap.process (spreadOut, diffuserGain);

                x += diffuseNow * (spreadOut - x);
            }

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
