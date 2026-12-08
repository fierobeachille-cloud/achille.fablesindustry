#pragma once

#include "AutoGain.h"
#include "Brightness.h"
#include "CompressorChain.h"
#include "GainHistory.h"
#include "MacroCurves.h"

#include <juce_audio_basics/juce_audio_basics.h>

#include <array>

// Le chemin complet du signal (fiche § 03, brief V2), sans dépendance à l'APVTS (testable directement) :
//   entrée brute -> INPUT (gain lissé, jamais compensé : brief V3) -> chaîne FET / OPTO || PARALLEL -> BRIGHTNESS
//   -> gain de sortie (AUTO GAIN + OUTPUT, en dB) -> BYPASS (fondu avec l'entrée brute) -> sortie.
// COMPRESS = 0 % : la chaîne est entièrement contournée ; BRIGHTNESS = 0 % : les filtres aussi. Les deux à 0 % avec
// INPUT et OUTPUT = 0 dB (AUTO GAIN vaut alors 0 dB) : sortie = entrée, au bit près. L'entrée et la
// sortie de 0 % se font par un fondu de 20 ms ; en revenant à 0 %, la chaîne attend que COMPRESS ait fini de glisser
// (100 ms) avant ce fondu, pour que le gain de sortie redescende avec elle. Traitement par tranches fixes de 256
// échantillons : aucune allocation, n'importe quelle taille de bloc (0, 1, 4096...). Latence 0.
class CalyxEngine
{
public:
    static constexpr int chunk = 256;        // tranche de travail (tableaux fixes)
    static constexpr int controlInterval = 32;  // réglages de la chaîne recalculés tous les 32 échantillons

    void prepare (double sampleRate) noexcept;
    void reset() noexcept;

    // Réglages (appelés au début de chaque bloc par le processeur ; valeurs réelles).
    void setInputDb (float db) noexcept { inputGain.setTargetValue (Dynamics::dbToGain (db)); }
    void setCompress (float percent) noexcept;
    void setBrightness (float percent) noexcept;
    void setRelease (float multiplier) noexcept { release = juce::jlimit (MacroCurves::releaseMin, MacroCurves::releaseMax, multiplier); }

    // Gain de sortie : compensation d'AUTO GAIN (si activé) + OUTPUT, en dB. OUTPUT garde sa valeur manuelle.
    void setOutputDb (float db) noexcept;
    void setAutoGainEnabled (bool enabled) noexcept;
    // Compensation appliquée par AUTO GAIN en ce moment (dB) : 0 quand il est désactivé.
    float getAutoGainDb() const noexcept { return autoGainEnabled ? getAutoGainTargetDb() : 0.0f; }
    // Compensation calculée (dB), qu'AUTO GAIN soit actif ou non : 0 quand rien n'est engagé.
    float getAutoGainTargetDb() const noexcept { return autoGainTarget.load (std::memory_order_relaxed); }
    const AutoGain& getAutoGain() const noexcept { return autoGainMeter; }

    // BYPASS global (fiche § 08) : fondu de 3 ms à gain constant vers l'entrée brute, au même échantillon (aucun retard).
    // La chaîne continue de tourner pendant le bypass : au retour, le traitement reprend sans saut.
    void setBypass (bool shouldBypass) noexcept { bypassMix.setTargetValue (shouldBypass ? 1.0f : 0.0f); }
    bool isBypassed() const noexcept { return bypassMix.getTargetValue() > 0.5f; }

    // Traite en place 1 ou 2 canaux.
    void process (float* const* channels, int numChannels, int numSamples) noexcept;

    const CompressorChain& getChain() const noexcept { return chain; }
    const Brightness& getBrightness() const noexcept { return brightness; }

    // Réduction de gain moyenne pour l'écran de gain (dB) : celle de la chaîne, dosée par l'entrée / sortie de 0 % ; 0 quand la
    // chaîne est contournée. Lue par l'interface (atomique).
    float getDisplayReduction() const noexcept { return displayReduction.load (std::memory_order_relaxed); }
    bool isChainEngaged() const noexcept { return engage.getCurrentValue() > 0.0f || engage.getTargetValue() > 0.0f; }

    // Écran de gain : une colonne toutes les 10 ms (réduction ci-dessus et crête de ce qui part vers l'hôte). Ne change
    // rien au son. Lue par l'interface (file sans lock).
    GainHistory& getGainHistory() noexcept { return gainHistory; }

private:
    void processChunk (float* const* channels, int numChannels, int numSamples) noexcept;
    void applyInput (float* const* channels, int numChannels, int numSamples) noexcept;
    void processTreated (float* const* channels, int numChannels, int numSamples) noexcept;
    void updateOutputTarget() noexcept;
    float computeAutoGainDb() const noexcept;
    void refreshAutoGain() noexcept;  // cible d'AUTO GAIN recalculée ; le gain de sortie ne bouge que si elle change

    CompressorChain chain;
    Brightness brightness;
    double sampleRate = 48000.0;
    juce::SmoothedValue<float> inputGain { 1.0f }, outputGain { 1.0f }, compress { 0.0f }, engage { 0.0f }, bypassMix { 0.0f };
    float settingsCompress = -1.0f, settingsRelease = -1.0f;  // derniers réglages envoyés à la chaîne
    float release = 1.0f, outputDb = 0.0f;
    AutoGain autoGainMeter;
    bool autoGainEnabled = true;
    int controlCountdown = 0;  // grille continue des réglages de chaîne
    std::atomic<float> displayReduction { 0.0f }, autoGainTarget { 0.0f };
    GainHistory gainHistory;

    std::array<std::array<float, chunk>, 2> dry {}, wet {};
};
