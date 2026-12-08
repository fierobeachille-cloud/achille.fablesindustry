#pragma once

#include "BusComp.h"
#include "Ducker.h"
#include "FormantShifter.h"
#include "ModuleHost.h"
#include "Params.h"
#include "SlapEngine.h"
#include "VoicePrep.h"

#include "dsp/core/FixedDelay.h"

#include <array>
#include <atomic>
#include <memory>

// Réglages d'un bloc, lus une fois sur les paramètres de l'hôte (thread audio).
struct RackSettings
{
    std::array<int, Params::numModules> mode {};
    std::array<float, Params::numModules> knob {}, level {};
    std::array<bool, Params::numModules> on {};
    int delayDivision = 1;
    float duck = 0.3f, width = 100.0f, comp = 0.0f, outputDb = 0.0f, delayToReverb = 0.0f;
    bool duckFast = false;
    bool throwOn = false;  // THROW tenu : la voix part dans Delay et Reverb (voir Rack::effectiveSettings)
    int solo = -1;         // module écouté seul (-1 : aucun) ; pas un paramètre de l'hôte
    bool bypass = false;   // BYPASS : entrées des modules fermées, les traînes finissent (jamais de voix sèche)
    bool cutTails = false; // demande ponctuelle : couper aussi les traînes (fondu de 50 ms, puis tout repart à zéro)
};

// Une branche du rack : un effet 100 % wet, sa porte d'entrée (ON / OFF : la queue continue), son niveau (FX LEVEL) et sa
// mise en veille. Chaque famille d'effets dérive de cette classe et ne fait que « configure » et « render ».
class Branch
{
public:
    virtual ~Branch() = default;

    void prepareBranch (double sampleRate, int maxBlock)
    {
        rate = sampleRate;
        gate.reset (sampleRate, 0.012);
        gain.reset (sampleRate, 0.03);
        prepare (sampleRate, maxBlock);
        silenceLimit = (int) (0.25 * sampleRate);
        resetBranch();
    }

    void resetBranch() noexcept
    {
        gate.setCurrentAndTargetValue (0.0f);
        gain.setCurrentAndTargetValue (0.0f);
        asleep = true;
        silentSamples = 0;
        sleep();
    }

    // Une branche dort quand elle est inaudible : FX LEVEL à zéro, ou coupée et sa queue éteinte (brief §5).
    bool isAsleep() const noexcept { return asleep; }

    // Traite la branche : input (2 canaux) -> out (2 canaux, écrasé). Renvoie false si la branche dort (out non écrit).
    bool processBranch (const float* const* input, float* const* out, int numSamples, int mode, float knob,
                        float levelGain, bool on) noexcept;

    float takePeak() noexcept { return peak.exchange (0.0f, std::memory_order_relaxed); }

    virtual int getLatencySamples() const noexcept { return 0; }

protected:
    virtual void prepare (double sampleRate, int maxBlock) = 0;
    virtual void configure (int mode, float knob) noexcept = 0;
    virtual void render (float* const* data, int numSamples) noexcept = 0;
    virtual void sleep() noexcept = 0;  // l'état repart propre au réveil

    double rate = 48000.0;

private:
    juce::SmoothedValue<float> gate, gain;
    bool asleep = true;
    int silentSamples = 0, silenceLimit = 12000;
    std::atomic<float> peak { 0.0f };
};

// Les sept branches et la chaîne globale (brief §5) :
//   entrée voix -> analyse d'enveloppe (ducking) -> préparation (VoicePrep : coupe-bas + de-esser vers Slap, Delay,
//   Reverb, Pitch ; niveau constant devant les saturations de Slap et Color) -> sept branches en parallèle -> ducking
//   des seules branches autorisées -> somme wet -> WIDTH -> COMP -> OUTPUT -> protection -0,3 dBFS -> sortie. Aucun
//   signal sec en sortie, même en BYPASS (sur un aux, laisser passer la voix la doublerait).
class Rack
{
public:
    Rack();
    ~Rack();

    void prepare (double sampleRate, int maxBlockSize);
    void reset() noexcept;

    // input : 1 ou 2 canaux ; output : 1 ou 2 canaux (peut être le même tampon que input).
    void process (const float* const* input, int numInputChannels, float* const* output, int numOutputChannels,
                  int numSamples, const RackSettings& settings, const TransportInfo& transport) noexcept;

    // Latence fixe déclarée à l'hôte : celle du suréchantillonnage de la Distortion de Chrysalis (Color). Toutes les autres
    // branches sont retardées d'autant : elles restent alignées entre elles et avec la piste sèche (la PDC la compense).
    int getLatencySamples() const noexcept { return latency; }
    static constexpr double tailSeconds = 16.0;

    // Mesures pour l'interface (écrites par l'audio, lues par l'interface).
    struct Meters
    {
        std::atomic<float> inPeak { 0.0f }, wetPeak { 0.0f }, outPeak { 0.0f };
        std::atomic<float> inRms { 0.0f }, outRms { 0.0f };
        std::atomic<float> duckDb { 0.0f }, compDb { 0.0f };
        std::atomic<bool> clipped { false };  // la protection de sortie a agi (lu et remis à zéro par l'interface)
        std::array<std::atomic<float>, Params::numModules> branchPeak {};
    };

    Meters meters;

    Branch& getBranch (Params::Module m) noexcept { return *branches[(size_t) m]; }

private:
    void processChunk (const float* const* input, int numInputChannels, float* const* output, int numOutputChannels,
                       int numSamples, const RackSettings& settings) noexcept;

    // Réglages réellement joués : THROW (niveaux de Delay et Reverb remontés, entrées ouvertes, puis retour progressif
    // après le relâchement), SOLO (les autres modules à zéro) et BYPASS (toutes les entrées fermées).
    RackSettings effectiveSettings (const RackSettings& s, int numSamples) noexcept;

public:
    // THROW : niveaux minimaux pendant un throw (FX LEVEL en %), durée gardée après le relâchement (la traîne sonne),
    // puis retour au niveau réglé.
    static constexpr float throwDelayLevel = 80.0f, throwReverbLevel = 70.0f, throwHoldSeconds = 4.0f, throwFadeSeconds = 2.0f;

    // Protection de sortie : transparente sous -1 dBFS, courbe douce jusqu'au plafond de -0,3 dBFS.
    static float safetyClip (float x) noexcept
    {
        constexpr float knee = 0.8913f, ceiling = 0.9661f;
        const auto a = std::abs (x);

        if (a <= knee)
            return x;

        return std::copysign (knee + (ceiling - knee) * std::tanh ((a - knee) / (ceiling - knee)), x);
    }

private:
    std::array<std::unique_ptr<Branch>, Params::numModules> branches;
    std::unique_ptr<ModuleHost> width;
    Ducker ducker;
    BusComp comp;
    SendFilter sendFilter;
    DriveLeveler leveler;
    FixedDelay alignDelay;  // retarde la somme des branches sans latence (tout sauf Color)

    juce::AudioBuffer<float> inBuffer, sendBuffer, stagedBuffer, branchBuffer, wetBuffer, alignedBuffer, reverbInput;
    std::vector<float> duckDb;
    juce::SmoothedValue<float> outputGain { 1.0f }, delaySend;
    double sampleRate = 48000.0;
    int maxBlock = 512, latency = 0;
    int throwHold = 0;
    float throwBoost = 0.0f;
    juce::SmoothedValue<float> cutGain { 1.0f };  // coupure des traînes : descend à 0, remet le rack à zéro, remonte
    bool cutting = false;
    float inRmsState = 0.0f, outRmsState = 0.0f, rmsCoeff = 0.0f;

    struct WidthParams
    {
        ModuleHost::Param width = nullptr, highWidth = nullptr, spread = nullptr, bassMono = nullptr;
    } widthParams;
};
