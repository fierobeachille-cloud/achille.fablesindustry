#pragma once

#include "../EffectModule.h"
#include "../core/CaptureBuffer.h"

// Catalogue v9 §16, module 17 (Creative) : inversion en temps réel par segments calés sur le tempo. Pendant chaque
// segment, on rejoue le segment précédent à l'envers : à u échantillons du début du segment, on lit l'entrée d'il y a
// 2u + 1 échantillons. Divisions de 1/16 à 2 mesures, bouton T (triolets), comme le HalfTime.
// Transition : chaque segment monte en fondu (Fade, de 1 à 60 % du segment : court = coupé net, long = « swell ») et
// redescend en 6 ms ; jamais de clic à la jointure. Au démarrage, tant qu'aucun segment entier n'est capturé, le son
// passe tel quel (puis bascule à l'envers à la jointure suivante). Segments alignés sur la position de l'hôte quand il joue ; sinon,
// horloge interne au dernier tempo connu.
class Reverse : public EffectModule
{
public:
    Reverse();

    void setTransport (const TransportInfo& newTransport) noexcept override { transport = newTransport; }
    double getTailSeconds() const noexcept override;

    static const juce::StringArray& divisionNames();

protected:
    void addModuleParameters (juce::AudioProcessorParameterGroup& group) override;
    void attachModule (juce::AudioProcessorValueTreeState& apvts) override;
    void prepareModule (const juce::dsp::ProcessSpec& spec) override;
    void processWet (juce::dsp::AudioBlock<float> block) noexcept override;
    void resetModule() noexcept override;

private:
    double segmentBeats() const noexcept;
    float fadeTarget() const noexcept;  // fraction du segment, macro comprise

    std::atomic<float>* divisionParam = nullptr;
    std::atomic<float>* tripletParam = nullptr;
    std::atomic<float>* fadeParam = nullptr;

    TransportInfo transport;
    double sampleRate = 44100.0, lastBpm = 120.0;
    double beatPosition = 0.0;      // horloge interne (noires), recalée sur l'hôte quand il joue
    double lastSegmentBeats = 1.0;
    CaptureBuffer capture;
    juce::SmoothedValue<float> fade;
    float switchGain = 1.0f;        // changement de longueur : descente, bascule au silence, remontée
    float outGain = 0.0f;           // enveloppe du segment (fondu d'entrée, fondu de sortie)

    // Tant qu'aucun segment entier n'a été capturé (au démarrage), le son passe tel quel : on ne rejoue jamais du vide.
    double capturedSamples = 0.0, previousU = 0.0;
    bool segmentReady = false;
};
