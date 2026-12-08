#pragma once

#include "../EffectModule.h"
#include "../core/CaptureBuffer.h"

#include <array>

// HalfTime (brief v9 §10) : le son est capturé en continu ; sur chaque cycle, le premier segment (une division
// musicale : 1/16T à 8 mesures) est rejoué au ralenti, 1,5x, 2x, 3x ou 4x plus lentement, calé sur la grille du
// morceau.
//
// Deux façons de ralentir (réglage Pitch, posé par le caractère) :
//   - Down (Tape) : lecture plus lente, la hauteur descend (2x = une octave), comme un disque ralenti ;
//   - Keep (Crystal) : grains lus à vitesse normale (fenêtres de Hann à 50 %), la hauteur est conservée.
// Caractères : Tape, Crystal, Soft, Heavy (saturation + sous-grave), Extreme (grands grains instables),
// Quarter (raccourci 4x), Drunk (vitesse qui dérive), Stop (arrêt de platine à la fin de chaque cycle).
//
// Synchro : un cycle dure vitesse x division. Les cycles repartent ensemble avec la mesure : sur la plus petite durée
// commune entre le cycle et la mesure (4 mesures au plus), sinon le dernier cycle est recoupé à la barre de mesure.
// Sans hôte : 120 BPM interne. Fade In / Fade Out : montée et descente de l'effet (bouton Engage), d'instantané à
// 16 mesures. Band : passe-haut et passe-bas (12 dB/oct) sur le signal ralenti. Pas de latence.
class Halftime : public EffectModule
{
public:
    Halftime();

    void setTransport (const TransportInfo& hostInfo) noexcept override { transport = hostInfo; transportFresh = true; }

    // Pour l'interface (lecture sans verrou) : forme d'onde du segment du cycle en cours, position de lecture
    // dans le segment (0..1) et niveau d'enclenchement (fondus).
    static constexpr int numPeaks = 128;
    float getPeak (int index) const noexcept { return peaks[(size_t) index].load (std::memory_order_relaxed); }
    float getPlayhead() const noexcept { return playhead.load (std::memory_order_relaxed); }
    float getEngageLevel() const noexcept { return engageLevel.load (std::memory_order_relaxed); }

    static const juce::StringArray& divisionNames();
    static const juce::StringArray& speedNames();
    static const juce::StringArray& fadeNames();

    // Durée (ticks de 1/48 de noire) au bout de laquelle les cycles repartent avec la mesure.
    static double unitTicksFor (std::int64_t cycleTicks, std::int64_t barTicks) noexcept;

protected:
    MixLaw getMixLaw() const noexcept override { return MixLaw::equalPower; }
    void addModuleParameters (juce::AudioProcessorParameterGroup& group) override;
    void attachModule (juce::AudioProcessorValueTreeState& apvts) override;
    void prepareModule (const juce::dsp::ProcessSpec& spec) override;
    void processWet (juce::dsp::AudioBlock<float> block) noexcept override;
    void resetModule() noexcept override;

private:
    // Une tête de lecture : un cycle en cours de lecture. t = échantillons depuis le début du cycle,
    // delay = distance au présent (mode Tape), grains (mode Keep).
    // Chaque tête a son propre fondu (montée à son départ, descente quand une plus récente démarre) : plusieurs
    // départs rapprochés (changement de division, recalage sur l'hôte) ne coupent jamais une tête en plein son.
    struct Head
    {
        bool active = false;
        double t = 0.0;
        double delay = 0.0;
        double cycleSamples = 1.0;
        double segmentSamples = 1.0;  // longueur du passage capturé que la tête rejoue
        std::array<double, 2> grainDelay {};
        double grainPhase = 0.0;  // 0..1 dans le grain courant (le second est décalé d'une demi-longueur)
        float level = 0.0f;       // avancement du fondu, 0..1 (gain = sin (level x pi/2))
        float direction = 1.0f;   // +1 : monte, -1 : descend
        bool keepPitch = false;   // façon de lire, fixée au départ : changer de Pitch passe par un fondu entre têtes
    };

    static constexpr int maxHeads = 4;

    struct Svf
    {
        float ic1 = 0.0f, ic2 = 0.0f;
        void reset() noexcept { ic1 = ic2 = 0.0f; }

        // Renvoie le passe-haut, met le passe-bas dans lowOut.
        float process (float x, float a1, float a2, float a3, float& lowOut) noexcept
        {
            constexpr float k = juce::MathConstants<float>::sqrt2;
            const auto v3 = x - ic2;
            const auto v1 = a1 * ic1 + a2 * v3;
            const auto v2 = ic2 + a2 * ic1 + a3 * v3;
            ic1 = 2.0f * v1 - ic1;
            ic2 = 2.0f * v2 - ic2;
            lowOut = v2;
            return x - k * v1 - v2;
        }
    };

    struct Timing
    {
        double ticksPerSample = 0.0;   // 48 ticks par noire
        double cycleTicks = 96.0, unitTicks = 192.0, segmentSamples = 1.0, cycleSamples = 2.0;
        double speed = 2.0;
    };

    Timing computeTiming() const noexcept;
    float colourHighCut() const noexcept;  // High cut et Drive effectifs, macro Color comprise
    float colourDrive() const noexcept;
    void startHead (double t, const Timing& timing, bool keepPitch) noexcept;
    float readHead (Head& head, int channel, float grainWindow) const noexcept;
    double insideSegment (const Head& head, double delay) const noexcept;
    void advanceHead (Head& head, double rate, double grainSamples, double speed) noexcept;
    double fadeSamples (int choice, const Timing& timing) const noexcept;
    void filterCoeffs (float hz, float& a1, float& a2, float& a3) const noexcept;

    std::atomic<float>* divisionParam = nullptr;
    std::atomic<float>* tripletParam = nullptr;
    std::atomic<float>* speedParam = nullptr;
    std::atomic<float>* pitchParam = nullptr;
    std::atomic<float>* smoothParam = nullptr;
    std::atomic<float>* grainParam = nullptr;
    std::atomic<float>* jitterParam = nullptr;
    std::atomic<float>* driveParam = nullptr;
    std::atomic<float>* subParam = nullptr;
    std::atomic<float>* wobbleParam = nullptr;
    std::atomic<float>* brakeParam = nullptr;
    std::atomic<float>* lowCutParam = nullptr;
    std::atomic<float>* highCutParam = nullptr;
    std::atomic<float>* fadeInParam = nullptr;
    std::atomic<float>* fadeOutParam = nullptr;
    std::atomic<float>* engageParam = nullptr;

    TransportInfo transport;
    bool transportFresh = false;

    CaptureBuffer capture;
    double sampleRate = 44100.0;
    double unitPos = 0.0;       // position (ticks) dans l'unité de recalage (cycles alignés sur la mesure)
    int cycleIndex = -1;

    std::array<Head, maxHeads> heads;  // la plus récente lit le cycle en cours, les autres finissent leur fondu
    int newest = -1;
    float headFadeStep = 0.001f;       // avancement du fondu par échantillon (réglage Smooth)

    float engage = 0.0f;        // 0 = son direct, 1 = halftime (Fade In / Fade Out)
    juce::uint32 random = 0x9e3779b9u;
    double wobblePhase = 0.0;

    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> lowCutHz { 20.0f }, highCutHz { 20000.0f };
    juce::SmoothedValue<float> driveAmount, subAmount;  // Heavy : lissés (changement de caractère ou de preset sans clic)
    std::array<Svf, 2> lowCut, highCut;
    std::array<float, 2> subState {};
    float subCoeff = 0.01f;

    std::array<std::atomic<float>, numPeaks> peaks {};
    std::atomic<float> playhead { 0.0f }, engageLevel { 0.0f };
};
