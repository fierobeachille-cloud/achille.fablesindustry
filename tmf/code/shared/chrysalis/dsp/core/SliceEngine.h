#pragma once

#include <juce_dsp/juce_dsp.h>

#include "CaptureBuffer.h"
#include "../EffectModule.h"

#include <atomic>

// Ce qu'un module à pas (Splinter, Mutation) montre à l'interface : la jauge des pas sur sa bande.
struct StepActivitySource
{
    virtual ~StepActivitySource() = default;
    virtual int getStepCount() const noexcept = 0;
    virtual int getActiveStep() const noexcept = 0;
    virtual int getActiveKind() const noexcept = 0;
};

// Moteur de tranches (brief v14 §4-5), partagé par Scatter et Mutation : l'audio entrant est enregistré en continu,
// la boucle (1 ou 2 mesures, calée sur la grille de l'hôte) est découpée en pas, et chaque pas joue soit le son
// direct, soit une autre tranche récente, éventuellement transformée.
//
// Ce que joue un pas est décidé par le module (fonction pure du n° du pas et du n° de la boucle) : le moteur ne garde
// aucun hasard, donc un même réglage redonne le même motif, quelle que soit la taille des blocs ou le rendu hors-ligne.
//
// Règles :
// - Un pas « original » joue le son direct, sans retard : Amount 0 % (tous les pas originaux) = signal sec exact,
//   latence 0. Entre deux pas originaux, aucun fondu.
// - Un pas déplacé joue la tranche j la plus récente : celle de la boucle en cours si elle est déjà passée (j < k),
//   sinon celle de la boucle précédente. Tant qu'une boucle entière n'a pas été enregistrée, tout est direct.
// - Chaque changement de source se fait par fondus courts (Fade, 2 à 8 ms) : jamais de clic. Les sous-pas (stutter,
//   gate) et la fin d'un tape stop ont aussi leurs fondus.
// - Sans transport de l'hôte (Standalone, arrêt) : horloge interne au dernier tempo connu (120 BPM au départ).
class SliceEngine
{
public:
    enum class Glitch { none, tapeStop, reverse, stutter, halfSpeed, pitchUp, gate, numGlitches };
    enum class Kind { original, moved, repeat, rest };

    // Ce que joue un pas.
    struct Step
    {
        Kind kind = Kind::original;
        int source = 0;                // pas joué (même boucle si déjà passé, sinon boucle précédente)
        Glitch glitch = Glitch::none;
        int subdivisions = 2;          // stutter : 2 à 4 sous-pas

        bool isOriginal() const noexcept { return kind == Kind::original && glitch == Glitch::none; }
    };

    struct Settings
    {
        double loopBeats = 4.0;        // longueur de la boucle, en noires
        int steps = 16;                // nombre de pas dans la boucle (max maxSteps)
        double swing = 0.0;            // 0 à 0,5 : les pas impairs commencent plus tard
        float fadeMs = 4.0f;           // fondus aux frontières (2 à 8 ms)
        float tapeStopLength = 0.8f;   // fraction du pas sur laquelle la bande ralentit jusqu'à l'arrêt
    };

    static constexpr int maxSteps = 128;
    static constexpr double fallbackBpm = 120.0;

    void prepare (int numChannels, double newSampleRate, double maxLoopBeats = 8.0, double minBpm = 30.0)
    {
        sampleRate = newSampleRate;
        // Deux boucles (la tranche la plus ancienne qu'on puisse lire est au début de la boucle précédente) + marge.
        const auto seconds = 2.0 * maxLoopBeats * 60.0 / minBpm + 0.5;
        capture.prepare (numChannels, (int) std::ceil (seconds * sampleRate));
        reset();
    }

    void reset() noexcept
    {
        capture.reset();
        capturedSamples = 0.0;
        currentStep = -1;
        currentLoop = std::numeric_limits<juce::int64>::min();
        beatPosition = transport.hasPosition ? transport.ppq : 0.0;
        activeStep.store (-1, std::memory_order_relaxed);
        activeKind.store (0, std::memory_order_relaxed);
    }

    void setTransport (const TransportInfo& info) noexcept { transport = info; }

    // Tempo effectif (dernier connu, 120 BPM sans hôte).
    double getBpm() const noexcept { return lastBpm; }

    // Position musicale (noires) : n° de la boucle en cours, pour les modules qui font évoluer leur motif.
    juce::int64 getLoopIndex() const noexcept { return currentLoop; }

    // Pour l'interface : pas en cours de lecture (-1 si aucun) et sa nature (0 direct, 1 déplacé, 2 répété,
    // 3 silence, 10 + glitch si transformé). Lu à chaque image ; écrit par le thread audio.
    int getActiveStep() const noexcept { return activeStep.load (std::memory_order_relaxed); }
    int getActiveKind() const noexcept { return activeKind.load (std::memory_order_relaxed); }

    int getNumChannels() const noexcept { return capture.getNumChannels(); }

    // decide (int step, juce::int64 loop) -> Step : appelée au début de chaque pas (et pour le pas suivant).
    template <typename Decide>
    void process (juce::dsp::AudioBlock<float> block, const Settings& settings, Decide&& decide) noexcept
    {
        const auto numChannels = juce::jmin ((int) block.getNumChannels(), capture.getNumChannels());
        const auto numSamples = (int) block.getNumSamples();

        if (transport.bpm > 1.0)
            lastBpm = juce::jlimit (20.0, 400.0, transport.bpm);

        if (transport.isPlaying && transport.hasPosition)
            beatPosition = transport.ppq;

        const auto steps = juce::jlimit (1, maxSteps, settings.steps);
        const auto loopBeats = juce::jmax (0.0625, settings.loopBeats);
        const auto stepBeats = loopBeats / (double) steps;
        const auto swing = juce::jlimit (0.0, 0.5, settings.swing);
        const auto beatsPerSample = lastBpm / 60.0 / sampleRate;
        const auto fadeSamples = juce::jmax (8.0, juce::jlimit (2.0, 8.0, (double) settings.fadeMs) * 0.001 * sampleRate);
        const auto maxDelay = (double) capture.capacity() - 8.0;
        const auto loopSamples = loopBeats / beatsPerSample;
        tapeStopFraction = juce::jlimit (0.5, 1.0, (double) settings.tapeStopLength);

        for (int i = 0; i < numSamples; ++i)
        {
            for (int c = 0; c < numChannels; ++c)
                capture.write (c, block.getChannelPointer ((size_t) c)[i]);

            // Où sommes-nous : boucle, pas (avec swing : dans chaque paire, le premier pas est plus long).
            const auto loop = (juce::int64) std::floor (beatPosition / loopBeats);
            auto inLoop = beatPosition - (double) loop * loopBeats;
            inLoop = juce::jlimit (0.0, loopBeats, inLoop);
            const auto geometry = locate (inLoop, stepBeats, steps, swing);

            if (geometry.step != currentStep || loop != currentLoop)
                startStep (geometry.step, loop, steps, loopSamples, (geometry.length - (inLoop - geometry.start)) / beatsPerSample, decide);

            capturedSamples += 1.0;

            // Son direct : tel quel (pas original et ses voisins originaux : gain exactement 1).
            const auto& step = current;
            const auto w = inLoop - geometry.start;                   // position dans le pas (noires)
            const auto stepLength = geometry.length;
            const auto remaining = (stepLength - w) / beatsPerSample; // échantillons avant la fin du pas
            const auto elapsed = w / beatsPerSample;

            float gain = 1.0f;

            if (fadeIn)
                gain = juce::jmin (gain, (float) (elapsed / fadeSamples));

            if (fadeOut)
                gain = juce::jmin (gain, (float) (remaining / fadeSamples));

            gain = juce::jlimit (0.0f, 1.0f, gain);

            if (step.isOriginal() || ! ready)
            {
                // Direct. Le fondu ne sert qu'à la jointure avec un pas qui n'est pas direct.
                if (gain < 1.0f)
                    for (int c = 0; c < numChannels; ++c)
                        block.getChannelPointer ((size_t) c)[i] *= smooth (gain);
            }
            else if (step.kind == Kind::rest)
            {
                for (int c = 0; c < numChannels; ++c)
                    block.getChannelPointer ((size_t) c)[i] = 0.0f;
            }
            else
            {
                // Tranche source : la plus récente (boucle en cours si déjà passée).
                const auto source = juce::jlimit (0, steps - 1, step.source);
                const auto sourceGeometry = stepGeometry (source, stepBeats, swing);
                auto envelope = gain;
                const auto w2 = sourcePosition (step, w, stepLength, sourceGeometry.length, beatsPerSample, fadeSamples,
                                                tapeStopFraction, envelope);
                const auto offset = source < geometry.step ? 0.0 : loopBeats;
                const auto delayBeats = inLoop + offset - (sourceGeometry.start + w2);
                const auto delay = delayBeats / beatsPerSample;

                if (delay < CaptureBuffer::minimumHermiteDelay || delay > maxDelay)
                {
                    for (int c = 0; c < numChannels; ++c)
                        block.getChannelPointer ((size_t) c)[i] *= smooth (gain);
                }
                else
                {
                    const auto g = smooth (envelope);

                    for (int c = 0; c < numChannels; ++c)
                        block.getChannelPointer ((size_t) c)[i] = g * capture.readHermite (c, delay);
                }
            }

            capture.advance();
            beatPosition += beatsPerSample;
        }
    }

    // Géométrie d'un pas dans la boucle (début et longueur en noires), swing compris.
    struct Geometry
    {
        int step = 0;
        double start = 0.0, length = 1.0;
    };

    static Geometry stepGeometry (int step, double stepBeats, double swing) noexcept
    {
        const auto pair = step / 2;
        const auto first = stepBeats * (1.0 + swing);
        const auto pairStart = (double) pair * 2.0 * stepBeats;
        return (step % 2 == 0) ? Geometry { step, pairStart, first }
                               : Geometry { step, pairStart + first, stepBeats * (1.0 - swing) };
    }

    static Geometry locate (double inLoop, double stepBeats, int steps, double swing) noexcept
    {
        const auto pair = juce::jlimit (0, juce::jmax (0, (steps - 1) / 2), (int) std::floor (inLoop / (2.0 * stepBeats)));
        auto geometry = stepGeometry (2 * pair, stepBeats, swing);

        if (inLoop >= geometry.start + geometry.length && 2 * pair + 1 < steps)
            geometry = stepGeometry (2 * pair + 1, stepBeats, swing);

        return geometry;
    }

private:
    // Courbe en S des fondus : pas d'angle.
    static float smooth (float x) noexcept { return x * x * (3.0f - 2.0f * x); }

    template <typename Decide>
    void startStep (int step, juce::int64 loop, int steps, double loopSamples, double stepSamples, Decide& decide) noexcept
    {
        const auto previousOriginal = currentStep < 0 || ! ready || current.isOriginal();
        // Même critère (marge d'un demi-pas) pour ce pas et pour le suivant : les deux décisions ne peuvent pas se
        // contredire à un échantillon près (sinon : descente oubliée, puis montée depuis zéro = clic).
        const auto margin = 0.5 * stepSamples;
        ready = capturedSamples >= loopSamples - margin;
        currentStep = step;
        currentLoop = loop;
        current = decide (step, loop);

        // Pas suivant (dans cette boucle ou la suivante) : connu d'avance pour savoir s'il faut descendre en fin de pas.
        const auto nextStep = step + 1 < steps ? step + 1 : 0;
        const auto nextLoop = step + 1 < steps ? loop : loop + 1;
        const auto next = decide (nextStep, nextLoop);
        const auto thisOriginal = ! ready || current.isOriginal();
        // Le pas suivant ne jouera une tranche que si une boucle entière sera enregistrée d'ici là.
        const auto nextReady = capturedSamples + stepSamples >= loopSamples - margin;
        const auto nextOriginal = ! nextReady || next.isOriginal();

        fadeIn = ! (previousOriginal && thisOriginal);
        fadeOut = ! (thisOriginal && nextOriginal);

        activeStep.store (step, std::memory_order_relaxed);
        activeKind.store (! ready ? 0 : current.glitch != Glitch::none ? 10 + (int) current.glitch : (int) current.kind,
                          std::memory_order_relaxed);
    }

    // Position lue dans la tranche source (noires) pour la position w du pas, selon la transformation ; ajuste
    // l'enveloppe pour les sous-pas et la fin du tape stop.
    static double sourcePosition (const Step& step, double w, double length, double sourceLength, double beatsPerSample,
                                  double fadeSamples, double tapeFraction, float& envelope) noexcept
    {
        const auto fadeBeats = fadeSamples * beatsPerSample;

        auto edgeFade = [&] (double position, double segment)
        {
            const auto toStart = position / fadeBeats, toEnd = (segment - position) / fadeBeats;
            envelope = juce::jmin (envelope, (float) juce::jlimit (0.0, 1.0, juce::jmin (toStart, toEnd)));
        };

        switch (step.glitch)
        {
            case Glitch::reverse:
                return juce::jmax (0.0, sourceLength - w);

            case Glitch::halfSpeed:
                return w * 0.5;

            case Glitch::pitchUp:
            {
                // Deux passages de la tranche, deux fois plus vite : fondu à la jointure du milieu.
                const auto half = length * 0.5;
                const auto position = std::fmod (w, half);
                edgeFade (position, half);
                return juce::jmin (sourceLength, 2.0 * position);
            }

            case Glitch::stutter:
            {
                const auto sub = length / (double) juce::jlimit (2, 4, step.subdivisions);
                const auto position = std::fmod (w, sub);
                edgeFade (position, sub);
                return position;
            }

            case Glitch::gate:
            {
                // Quatre sous-pas : joué, coupé, joué, coupé.
                const auto sub = length * 0.25;
                const auto index = (int) std::floor (w / sub);
                const auto position = w - (double) index * sub;

                if (index % 2 == 1)
                    envelope = 0.0f;
                else
                    edgeFade (position, sub);

                return std::fmod (w, sourceLength);
            }

            case Glitch::tapeStop:
            {
                // La vitesse descend en ligne droite jusqu'à 0 sur tapeLength : position = w - w² / (2 L).
                const auto tapeLength = juce::jmax (fadeBeats * 2.0, length * tapeFraction);
                const auto t = juce::jmin (w, tapeLength);
                const auto position = t - t * t / (2.0 * tapeLength);

                // Fin de la bande : descente avant l'arrêt complet (le son ne reste jamais figé).
                envelope = juce::jmin (envelope, (float) juce::jlimit (0.0, 1.0, (tapeLength - w) / fadeBeats));
                return position;
            }

            case Glitch::none:
            case Glitch::numGlitches:
            default:
                return std::fmod (w, sourceLength);
        }
    }

    CaptureBuffer capture;
    TransportInfo transport;
    double sampleRate = 44100.0, lastBpm = fallbackBpm, beatPosition = 0.0, capturedSamples = 0.0;
    int currentStep = -1;
    juce::int64 currentLoop = std::numeric_limits<juce::int64>::min();
    Step current;
    bool ready = false, fadeIn = false, fadeOut = false;
    double tapeStopFraction = 0.8;
    std::atomic<int> activeStep { -1 }, activeKind { 0 };
};
