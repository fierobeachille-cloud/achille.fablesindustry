#include "Halftime.h"
#include "../../ui/fables/FablesTheme.h"

#include "../DspUtils.h"
#include "../ParamFormat.h"

namespace
{
    constexpr double ticksPerBeat = 48.0;          // 1/48 de noire : divisions, triolets et vitesses tombent juste
    constexpr double margin = CaptureBuffer::minimumHermiteDelay + 1.0;
    constexpr int maxCaptureFrames = 1 << 21;      // ~44 s à 48 kHz : au-delà, la division est recoupée
    constexpr double resyncTolerance = 64.0;       // écart (échantillons) au-delà duquel on se recale sur l'hôte
    constexpr double fallbackBpm = 120.0;          // sans hôte (standalone)
    constexpr int controlInterval = 32;

    // Divisions (ticks) : 1/16, 1/8, 1/4, 1/2, puis 1, 2, 4, 8 mesures. Le bouton T (triolets) les multiplie par 2/3.
    constexpr std::array<int, 4> noteTicks { 12, 24, 48, 96 };
    constexpr std::array<int, 4> barCounts { 1, 2, 4, 8 };

    // Vitesses (ralentissement) : 1,5x, 2x, 3x, 4x, en fractions exactes.
    constexpr std::array<std::pair<int, int>, 4> speedRatios { { { 3, 2 }, { 2, 1 }, { 3, 1 }, { 4, 1 } } };

    // Fade In / Fade Out, en noires : instantané, 1/4, 1/2, puis 1 à 16 mesures (multipliées par la mesure).
    constexpr std::array<double, 8> fadeBeats { 0.0, 1.0, 2.0, -1.0, -2.0, -4.0, -8.0, -16.0 };  // négatif = mesures

    std::int64_t gcd (std::int64_t a, std::int64_t b) noexcept
    {
        while (b != 0)
        {
            const auto r = a % b;
            a = b;
            b = r;
        }

        return a;
    }

    float hz (const std::atomic<float>* p, float fallback) noexcept { return p != nullptr ? p->load() : fallback; }
}

const juce::StringArray& Halftime::divisionNames()
{
    static const juce::StringArray names { "1/16", "1/8", "1/4", "1/2", "1 Bar", "2 Bars", "4 Bars", "8 Bars" };
    return names;
}

const juce::StringArray& Halftime::speedNames()
{
    static const juce::StringArray names { "1.5X", "2X", "3X", "4X" };
    return names;
}

const juce::StringArray& Halftime::fadeNames()
{
    static const juce::StringArray names { "INST", "1/4", "1/2", "1 Bar", "2 Bars", "4 Bars", "8 Bars", "16 Bars" };
    return names;
}

double Halftime::unitTicksFor (std::int64_t cycleTicks, std::int64_t barTicks) noexcept
{
    // Les cycles repartent ensemble avec la mesure : sur la plus petite durée commune (4 mesures au plus) ;
    // sinon, sur le nombre entier de mesures qui contient un cycle (le dernier cycle est recoupé à la barre).
    const auto common = cycleTicks / gcd (cycleTicks, barTicks) * barTicks;

    if (common <= 4 * barTicks)
        return (double) common;

    return (double) (barTicks * ((cycleTicks + barTicks - 1) / barTicks));
}

Halftime::Halftime()
    : EffectModule ("halftime", "HalfTime", Fables::halftime)
{
    // Caractères (mini presets). Pitch : 0 = Down (Tape, la hauteur descend), 1 = Keep (grains, hauteur gardée).
    // Les doublons avec des modules dédiés (Reverse, Lo-Fi) ne sont pas repris (brief v9 §16.2).
    auto character = [] (float pitch, float smooth, float grain, float jitter, float drive, float sub, float wobble,
                         float brake, float lowcut, float highcut)
    {
        return std::vector<std::pair<juce::String, float>> {
            { "pitch", pitch }, { "smooth", smooth }, { "grain", grain }, { "jitter", jitter }, { "drive", drive },
            { "sub", sub }, { "wobble", wobble }, { "brake", brake }, { "lowcut", lowcut }, { "highcut", highcut },
            { "mix", 100.0f } };
    };

    auto quarter = character (0.0f, 30.0f, 90.0f, 0.0f, 0.0f, 2.0f, 0.0f, 0.0f, 25.0f, 9000.0f);
    quarter.push_back ({ "speed", 3.0f });  // raccourci de la vitesse 4X

    declareModes ({
        { "Tape",    character (0.0f, 30.0f, 90.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 25.0f, 12000.0f) },
        { "Crystal", character (1.0f, 35.0f, 80.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 60.0f, 20000.0f) },
        { "Soft",    character (1.0f, 90.0f, 160.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 40.0f, 9000.0f) },
        { "Heavy",   character (0.0f, 25.0f, 90.0f, 0.0f, 45.0f, 6.0f, 0.0f, 0.0f, 25.0f, 8000.0f) },
        { "Extreme", character (1.0f, 5.0f, 320.0f, 60.0f, 20.0f, 0.0f, 0.0f, 0.0f, 80.0f, 16000.0f) },
        { "Quarter", quarter },
        { "Drunk",   character (0.0f, 40.0f, 90.0f, 0.0f, 0.0f, 0.0f, 50.0f, 0.0f, 30.0f, 11000.0f) },
        { "Stop",    character (0.0f, 15.0f, 90.0f, 0.0f, 0.0f, 0.0f, 0.0f, 45.0f, 25.0f, 14000.0f) },
    });

    // Écran principal (brief v11 §5) : 3 éléments. LOOP (1/8 à 2 Bars, + T), SPEED (2X, 4X), macro Color.
    // Caractère, divisions et vitesses extrêmes, fondus, Smooth, Band : fenêtre avancée.
    declareModeRows (2);
    declareModesInAdvanced();
    declareMainChoice ("division", 1, { 1, 2, 3, 4, 5 });
    declareMainChoice ("speed", 1, { 1, 3 });

    // Color : à gauche le son ralenti s'assombrit (High cut jusqu'à /16), à droite il prend du grain (Drive).
    declareMacro ("Color");

    // Fenêtre avancée : deux groupes (brief v11 §5), 6 contrôles au plus chacun. Le curseur Band s'ajoute à SOUND.
    // Pitch, Grain, Jitter, Drive, Sub, Drift et Brake ne s'affichent plus : les caractères les posent (Tape = Down,
    // Crystal = Keep...), ils restent automatisables. Proposition de suppression : docs/QUESTIONS-MATIN.md.
    declareGroup ("Timing", { "division", "speed", "fadein", "fadeout", "trigger" });
    declareGroup ("Sound", { "mode", "smooth", "mix" });
    declareHiddenControls ({ "pitch", "grain", "jitter", "drive", "sub", "wobble", "brake" });
    declareCategory (ModuleCategory::creative);
}

void Halftime::addModuleParameters (juce::AudioProcessorParameterGroup& group)
{
    addChoice (group, "division", "Loop", divisionNames(), 2);
    addSwitch (group, "triplet", "Triplet", false);
    attachToggleToLastControl ("triplet", "T", "Triplet: the loop lasts 2/3 of the division (1/8 + T = 1/8T)");
    addChoice (group, "speed", "Speed", speedNames(), 1);
    addChoice (group, "pitch", "Pitch", { "Down", "Keep" }, 0);
    addKnob (group, "smooth", "Smooth", 30.0f);
    addKnob (group, "grain", "Grain", ParamFormat::skewed (20.0f, 400.0f, 100.0f), 90.0f, ParamFormat::ms);
    addKnob (group, "jitter", "Jitter", 0.0f);
    addKnob (group, "drive", "Drive", 0.0f);
    addKnob (group, "sub", "Sub", juce::NormalisableRange<float> (0.0f, 9.0f, 0.1f), 0.0f, ParamFormat::db);
    addKnob (group, "wobble", "Drift", 0.0f);
    addKnob (group, "brake", "Brake", 0.0f);
    addKnob (group, "lowcut", "Low cut", ParamFormat::skewed (20.0f, 2000.0f, 200.0f), 20.0f, ParamFormat::hz);
    markLastControlCustom();
    addKnob (group, "highcut", "High cut", ParamFormat::skewed (1000.0f, 20000.0f, 5000.0f), 20000.0f, ParamFormat::hz);
    markLastControlCustom();
    addChoice (group, "fadein", "Fade in", fadeNames(), 0);
    addChoice (group, "fadeout", "Fade out", fadeNames(), 0);
    addChoice (group, "trigger", "Trigger", { "Toggle", "Hold" }, 0);
    addSwitch (group, "engage", "Engage", true);
}

void Halftime::attachModule (juce::AudioProcessorValueTreeState& apvts)
{
    auto raw = [&] (const char* suffix) { return apvts.getRawParameterValue (paramId (suffix)); };
    divisionParam = raw ("division");
    tripletParam = raw ("triplet");
    speedParam = raw ("speed");
    pitchParam = raw ("pitch");
    smoothParam = raw ("smooth");
    grainParam = raw ("grain");
    jitterParam = raw ("jitter");
    driveParam = raw ("drive");
    subParam = raw ("sub");
    wobbleParam = raw ("wobble");
    brakeParam = raw ("brake");
    lowCutParam = raw ("lowcut");
    highCutParam = raw ("highcut");
    fadeInParam = raw ("fadein");
    fadeOutParam = raw ("fadeout");
    engageParam = raw ("engage");
}

void Halftime::prepareModule (const juce::dsp::ProcessSpec& spec)
{
    sampleRate = spec.sampleRate;
    capture.prepare ((int) juce::jmin (spec.numChannels, (juce::uint32) 2), maxCaptureFrames);
    lowCutHz.reset (sampleRate, 0.05);
    highCutHz.reset (sampleRate, 0.05);
    driveAmount.reset (sampleRate, 0.05);
    subAmount.reset (sampleRate, 0.05);
    subCoeff = 1.0f - std::exp (-juce::MathConstants<float>::twoPi * 90.0f / (float) sampleRate);
}

void Halftime::resetModule() noexcept
{
    capture.reset();
    unitPos = 0.0;
    cycleIndex = -1;
    heads = {};
    newest = -1;
    wobblePhase = 0.0;

    // Rallumé : l'effet arrive avec le Fade In.
    engage = 0.0f;

    for (auto* f : { &lowCut[0], &lowCut[1], &highCut[0], &highCut[1] })
        f->reset();

    subState.fill (0.0f);
    lowCutHz.setCurrentAndTargetValue (hz (lowCutParam, 20.0f));
    highCutHz.setCurrentAndTargetValue (colourHighCut());
    driveAmount.setCurrentAndTargetValue (colourDrive());
    subAmount.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (subParam->load()) - 1.0f);

    for (auto& peak : peaks)
        peak.store (0.0f, std::memory_order_relaxed);

    playhead.store (0.0f, std::memory_order_relaxed);
    engageLevel.store (0.0f, std::memory_order_relaxed);
}

// Macro Color (0,5 = réglages tels quels) : à gauche, le High cut descend jusqu'à 1/16 (son ralenti plus sombre) ;
// à droite, jusqu'à 40 points de Drive en plus (plus de grain).
float Halftime::colourHighCut() const noexcept
{
    const auto w = getMacro() - 0.5f;
    return juce::jlimit (300.0f, 20000.0f, hz (highCutParam, 20000.0f) * std::exp2 (8.0f * juce::jmin (0.0f, w)));
}

float Halftime::colourDrive() const noexcept
{
    const auto w = getMacro() - 0.5f;
    return juce::jlimit (0.0f, 1.0f, driveParam->load() * 0.01f + 0.8f * juce::jmax (0.0f, w));
}

Halftime::Timing Halftime::computeTiming() const noexcept
{
    Timing timing;
    const auto bpm = transport.bpm > 1.0 ? transport.bpm : fallbackBpm;
    timing.ticksPerSample = juce::jlimit (20.0, 400.0, bpm) / 60.0 * ticksPerBeat / sampleRate;

    const auto numerator = juce::jlimit (1, 32, transport.timeSigNumerator);
    const auto denominator = juce::jlimit (1, 32, transport.timeSigDenominator);
    const auto barTicks = (std::int64_t) juce::jmax (1, juce::roundToInt (numerator * ticksPerBeat * 4.0 / denominator));

    const auto division = juce::jlimit (0, 7, (int) divisionParam->load());
    auto divisionTicks = division < 4 ? (std::int64_t) noteTicks[(size_t) division]
                                      : barTicks * barCounts[(size_t) (division - 4)];

    // T : triolet, 2/3 de la division (toujours exact : les mesures font un multiple de 3 ticks).
    if (tripletParam != nullptr && tripletParam->load() >= 0.5f)
        divisionTicks = divisionTicks * 2 / 3;

    const auto [speedNum, speedDen] = speedRatios[(size_t) juce::jlimit (0, 3, (int) speedParam->load())];
    timing.speed = (double) speedNum / speedDen;

    // Cycle trop long pour le tampon (très lent tempo, 8 mesures en 4x) : la division est recoupée en moitiés.
    const auto maxCycleSamples = (double) capture.capacity() - margin - 0.2 * sampleRate;

    while (divisionTicks > 8 && (double) (divisionTicks * speedNum / speedDen) / timing.ticksPerSample > maxCycleSamples)
        divisionTicks /= 2;

    const auto cycleTicks = divisionTicks * speedNum / speedDen;
    timing.cycleTicks = (double) cycleTicks;
    timing.unitTicks = unitTicksFor (cycleTicks, barTicks);
    timing.segmentSamples = (double) divisionTicks / timing.ticksPerSample;
    timing.cycleSamples = (double) cycleTicks / timing.ticksPerSample;
    return timing;
}

double Halftime::fadeSamples (int choice, const Timing& timing) const noexcept
{
    const auto beats = fadeBeats[(size_t) juce::jlimit (0, 7, choice)];

    if (beats == 0.0)
        return 0.005 * sampleRate;  // instantané : 5 ms, sans clic

    const auto barBeats = juce::jlimit (1, 32, transport.timeSigNumerator) * 4.0 / juce::jlimit (1, 32, transport.timeSigDenominator);
    const auto inBeats = beats > 0.0 ? beats : -beats * barBeats;
    return inBeats * ticksPerBeat / timing.ticksPerSample;
}

void Halftime::startHead (double t, const Timing& timing, bool keepPitch) noexcept
{
    // Les têtes en cours descendent (depuis leur niveau actuel, sans saut) ; la nouvelle lit le cycle depuis son
    // début, comme si elle tournait depuis t échantillons (reprise en cours de cycle après un saut de l'hôte),
    // et monte. Tout premier départ (rien ne joue encore) : directement au niveau plein.
    bool anyActive = false;

    for (auto& head : heads)
    {
        anyActive = anyActive || head.active;
        head.direction = -1.0f;
    }

    // Place libre, sinon la tête la plus silencieuse.
    int slot = 0;

    for (int i = 0; i < maxHeads; ++i)
    {
        if (! heads[(size_t) i].active)
        {
            slot = i;
            break;
        }

        if (heads[(size_t) i].level < heads[(size_t) slot].level)
            slot = i;
    }

    const auto delay = margin + t * (1.0 - 1.0 / timing.speed);
    auto& head = heads[(size_t) slot];
    head.active = true;
    head.t = t;
    head.delay = delay;
    head.cycleSamples = timing.cycleSamples;
    head.segmentSamples = timing.segmentSamples;
    head.grainDelay = { delay, delay };
    head.grainPhase = 0.0;
    head.level = anyActive ? 0.0f : 1.0f;
    head.direction = 1.0f;
    head.keepPitch = keepPitch;
    newest = slot;

    for (auto& peak : peaks)
        peak.store (0.0f, std::memory_order_relaxed);
}

double Halftime::insideSegment (const Head& head, double delay) const noexcept
{
    // Une tête ne lit jamais au-delà de la fin de son passage : en fin de cycle (fondu de sortie, derniers grains),
    // elle relirait l'attaque de la note suivante par-dessus celle du nouveau cycle (double attaque). Passé la fin,
    // la lecture repart en arrière depuis la fin (miroir), sans saut.
    const auto endDelay = margin + head.t - head.segmentSamples;

    if (delay < endDelay)
        delay = 2.0 * endDelay - delay;

    return juce::jmin (delay, (double) capture.capacity() - 8.0);
}

float Halftime::readHead (Head& head, int channel, float grainWindow) const noexcept
{
    if (! head.keepPitch)
        return capture.readHermite (channel, insideSegment (head, head.delay));

    // Deux grains décalés d'une demi-longueur, fenêtres de Hann complémentaires (somme = 1).
    return grainWindow * capture.read (channel, (int) insideSegment (head, head.grainDelay[0]))
         + (1.0f - grainWindow) * capture.read (channel, (int) insideSegment (head, head.grainDelay[1]));
}

void Halftime::advanceHead (Head& head, double rate, double grainSamples, double speed) noexcept
{
    head.t += 1.0;
    head.delay = juce::jmin (head.delay + (1.0 - rate), (double) capture.capacity() - 8.0);

    if (! head.keepPitch)
        return;

    const auto before = head.grainPhase;
    head.grainPhase += 1.0 / grainSamples;

    // Chaque demi-grain, un grain repart (dans le créneau dont la fenêtre est à zéro) depuis la position
    // de lecture du moment : il lit ensuite à vitesse normale, la hauteur ne change pas.
    auto newGrainDelay = [&]
    {
        auto delay = margin + head.t * (1.0 - 1.0 / speed);
        const auto jitter = jitterParam->load() * 0.01;

        if (jitter > 0.0)
        {
            random = random * 1664525u + 1013904223u;
            delay += jitter * grainSamples * ((double) (random >> 8) / 16777216.0);
        }

        return juce::jlimit (margin, (double) capture.capacity() - 8.0, delay);
    };

    if (before < 0.5 && head.grainPhase >= 0.5)
        head.grainDelay[1] = newGrainDelay();

    if (head.grainPhase >= 1.0)
    {
        head.grainPhase -= 1.0;
        head.grainDelay[0] = newGrainDelay();
    }
}

void Halftime::filterCoeffs (float cutoff, float& a1, float& a2, float& a3) const noexcept
{
    constexpr float k = juce::MathConstants<float>::sqrt2;
    const auto g = std::tan (juce::MathConstants<float>::pi * juce::jmin (cutoff, (float) sampleRate * 0.45f) / (float) sampleRate);
    a1 = 1.0f / (1.0f + g * (g + k));
    a2 = g * a1;
    a3 = g * a2;
}

void Halftime::processWet (juce::dsp::AudioBlock<float> block) noexcept
{
    const auto numChannels = juce::jmin ((int) block.getNumChannels(), capture.getNumChannels());
    const auto numSamples = (int) block.getNumSamples();
    const auto timing = computeTiming();
    const bool keepPitch = pitchParam->load() >= 0.5f;
    const auto grainSamples = juce::jmax (32.0, (double) grainParam->load() * 0.001 * sampleRate);
    const auto smooth = smoothParam->load() * 0.01f;
    headFadeStep = (float) (1.0 / juce::jmax (1.0, (0.003 + 0.117 * smooth) * sampleRate));  // fondus de 3 à 120 ms

    // Au début de chaque bloc de l'hôte : on se cale sur sa grille (lecture, boucle, saut de position).
    if (transportFresh)
    {
        transportFresh = false;

        if (transport.hasPosition && transport.isPlaying)
        {
            auto expected = std::fmod (transport.ppq * ticksPerBeat, timing.unitTicks);

            if (expected < 0.0)
                expected += timing.unitTicks;

            auto difference = std::fmod (expected - unitPos + 1.5 * timing.unitTicks, timing.unitTicks) - 0.5 * timing.unitTicks;

            if (std::abs (difference) / timing.ticksPerSample > resyncTolerance)
            {
                unitPos = expected;
                cycleIndex = -1;
            }
        }
    }

    if (unitPos >= timing.unitTicks)
    {
        unitPos = std::fmod (unitPos, timing.unitTicks);
        cycleIndex = -1;
    }

    // Saturation (Heavy), sous-grave, dérive (Drunk), arrêt de platine (Stop).
    driveAmount.setTargetValue (colourDrive());
    subAmount.setTargetValue (juce::Decibels::decibelsToGain (subParam->load()) - 1.0f);
    const auto wobble = wobbleParam->load() * 0.01;
    const auto brake = brakeParam->load() * 0.01;

    // Enclenchement (bouton Engage) : Fade In / Fade Out calés sur le tempo.
    const auto engageTarget = engageParam->load() >= 0.5f ? 1.0f : 0.0f;
    const auto engageSamples = fadeSamples ((int) (engageTarget > engage ? fadeInParam->load() : fadeOutParam->load()), timing);
    const auto engageStep = (float) (1.0 / juce::jmax (1.0, engageSamples));

    lowCutHz.setTargetValue (hz (lowCutParam, 20.0f));
    highCutHz.setTargetValue (colourHighCut());
    float lowA1 = 1.0f, lowA2 = 0.0f, lowA3 = 0.0f, highA1 = 1.0f, highA2 = 0.0f, highA3 = 0.0f;
    filterCoeffs (lowCutHz.getCurrentValue(), lowA1, lowA2, lowA3);
    filterCoeffs (highCutHz.getCurrentValue(), highA1, highA2, highA3);

    for (int i = 0; i < numSamples; ++i)
    {
        if (i % controlInterval == 0 && (lowCutHz.isSmoothing() || highCutHz.isSmoothing()))
        {
            filterCoeffs (lowCutHz.skip (controlInterval), lowA1, lowA2, lowA3);
            filterCoeffs (highCutHz.skip (controlInterval), highA1, highA2, highA3);
        }

        // Nouveau cycle : nouvelle tête de lecture (fondu avec l'ancienne).
        const auto index = (int) (unitPos / timing.cycleTicks);

        if (index != cycleIndex)
        {
            cycleIndex = index;
            startHead ((unitPos - index * timing.cycleTicks) / timing.ticksPerSample, timing, keepPitch);
        }

        // Pitch changé (caractère, preset) : nouvelle tête au même point du cycle, fondu entre les deux façons de lire.
        if (newest >= 0 && heads[(size_t) newest].keepPitch != keepPitch)
            startHead (heads[(size_t) newest].t, timing, keepPitch);

        // Capture du présent (et forme d'onde du segment pour l'interface).
        float dry[2] {};

        for (int c = 0; c < numChannels; ++c)
        {
            dry[c] = block.getChannelPointer ((size_t) c)[i];
            capture.write (c, dry[c]);
        }

        auto& main = heads[(size_t) juce::jmax (0, newest)];

        if (main.t < timing.segmentSamples)
        {
            auto& peak = peaks[(size_t) juce::jlimit (0, numPeaks - 1, (int) (main.t / timing.segmentSamples * numPeaks))];
            const auto level = juce::jmax (std::abs (dry[0]), std::abs (dry[numChannels > 1 ? 1 : 0]));

            if (level > peak.load (std::memory_order_relaxed))
                peak.store (level, std::memory_order_relaxed);
        }

        // Vitesse de lecture de la tête du cycle en cours (mode Down) : dérive (Drunk), freinage en fin de cycle (Stop).
        auto rate = 1.0 / timing.speed;
        float brakeGain = 1.0f;

        if (wobble > 0.0)
        {
            wobblePhase += 1.0 / sampleRate;
            rate *= 1.0 + 0.025 * wobble * (std::sin (juce::MathConstants<double>::twoPi * 0.55 * wobblePhase)
                                              + 0.5 * std::sin (juce::MathConstants<double>::twoPi * 0.21 * wobblePhase + 1.0));
        }

        if (brake > 0.0)
        {
            const auto progress = main.t / main.cycleSamples;

            if (progress > 1.0 - brake)
            {
                const auto f = juce::jlimit (0.0, 1.0, (1.0 - progress) / brake);
                rate *= f * f;
                brakeGain = (float) juce::jmin (1.0, 4.0 * f * f);
            }
        }

        // Gain et fenêtre de grain de chaque tête (fondus à puissance constante : elles lisent des passages différents).
        std::array<float, maxHeads> gains {}, windows {};

        for (int h = 0; h < maxHeads; ++h)
        {
            const auto& head = heads[(size_t) h];

            if (! head.active)
                continue;

            // sin (level x pi / 2) et sin (pi x phase) par le sinus rapide (Q3 : plus de std::sin par échantillon et par tête).
            gains[(size_t) h] = DspUtils::fastSin2Pi (0.25f * head.level) * (h == newest ? brakeGain : 1.0f);
            windows[(size_t) h] = head.keepPitch ? juce::square (DspUtils::fastSin2Pi (0.5f * (float) head.grainPhase)) : 0.0f;
        }

        const auto drive = driveAmount.getNextValue();
        const auto driveGain = 1.0f + 4.0f * drive;
        const auto driveMakeUp = 1.0f / std::sqrt (driveGain);
        const auto subGain = subAmount.getNextValue();

        engage = engageTarget > engage ? juce::jmin (engageTarget, engage + engageStep)
                                       : juce::jmax (engageTarget, engage - engageStep);
        const auto wetGain = DspUtils::fastSin2Pi (0.25f * engage);
        const auto dryGain = DspUtils::fastSin2Pi (0.25f * engage + 0.25f);

        for (int c = 0; c < numChannels; ++c)
        {
            float y = 0.0f;

            for (int h = 0; h < maxHeads; ++h)
                if (heads[(size_t) h].active)
                    y += readHead (heads[(size_t) h], c, windows[(size_t) h]) * gains[(size_t) h];

            // Heavy : saturation douce (dosée entre le son propre et saturé) et sous-grave renforcé.
            if (drive > 0.0f)
                y += drive * (DspUtils::softClip (y * driveGain) * driveMakeUp - y);

            if (subGain > 0.0f)
            {
                auto& s = subState[(size_t) c];
                s += subCoeff * (y - s);
                y += subGain * s;
            }

            // Band : passe-haut (Low cut) puis passe-bas (High cut).
            float low = 0.0f;
            y = lowCut[(size_t) c].process (y, lowA1, lowA2, lowA3, low);
            highCut[(size_t) c].process (y, highA1, highA2, highA3, low);
            y = low;

            block.getChannelPointer ((size_t) c)[i] = dryGain * dry[c] + wetGain * y;
        }

        capture.advance();

        for (int h = 0; h < maxHeads; ++h)
        {
            auto& head = heads[(size_t) h];

            if (! head.active)
                continue;

            advanceHead (head, h == newest ? rate : 1.0 / timing.speed, grainSamples, timing.speed);
            head.level = juce::jlimit (0.0f, 1.0f, head.level + head.direction * headFadeStep);

            if (head.direction < 0.0f && head.level <= 0.0f)
                head.active = false;
        }

        unitPos += timing.ticksPerSample;

        if (unitPos >= timing.unitTicks)
        {
            unitPos -= timing.unitTicks;
            cycleIndex = -1;
        }
    }

    // Pour l'interface : position de lecture dans le segment, niveau d'enclenchement.
    const auto& main = heads[(size_t) juce::jmax (0, newest)];
    const auto source = main.keepPitch ? main.t / timing.speed : main.t - (main.delay - margin);
    playhead.store ((float) juce::jlimit (0.0, 1.0, source / timing.segmentSamples), std::memory_order_relaxed);
    engageLevel.store (engage, std::memory_order_relaxed);
}
