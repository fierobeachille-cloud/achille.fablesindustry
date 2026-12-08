#pragma once

#include <juce_core/juce_core.h>

#include <array>
#include <atomic>

// AUTO INPUT (fiche § 06) : analyse ponctuelle de l'entrée brute (avant INPUT), dans le thread audio, sans allocation.
// - Blocs de 10 ms ; détection de voix : plancher de bruit adaptatif (descend vite, remonte de 5 dB/s), bloc actif s'il
//   dépasse le plancher de 12 dB et -80 dBFS, et seulement dans une suite d'au moins 80 ms.
// - Estimation : RMS en énergie des blocs actifs, sans le 1 % de blocs les plus forts (une toux, un plosif ne faussent
//   rien) : la même grandeur que le « -18 dBFS RMS » qui a servi à calibrer COMPRESS. Fiable dès 2,5 s de voix cumulée et
//   une estimation stable à
//   ± 1 dB sur la dernière seconde : arrêt immédiat (souvent avant 5 s). Limite dure : 10 s d'audio reçu.
// - Gain visé : -18 dBFS RMS - niveau mesuré, borné par la marge de crête (99,9e centile des crêtes de blocs + gain
//   <= -3 dBFS) ; échec au-delà de ± 24 dB.
// - Échecs : voix quasi muette (RMS actif < -60 dBFS), saturée (plus de 0,1 % d'échantillons actifs à 0 dBFS), pas
//   fiable à 10 s, transport de l'hôte passé de lecture à arrêt, bypass engagé. Échec = INPUT précédent conservé.
// Le message thread lance (start), lit l'état et le résultat ; le thread audio seul écrit pendant l'écoute.
class AutoInput
{
public:
    enum class State { idle, listening, success, failed };
    enum class Failure { none, tooQuiet, saturated, unreliable, transportStopped, bypassed, outOfRange, noAudio };

    static constexpr float referenceDb = -18.0f;
    // Zone optimale affichée sur le meter IN (RMS, après INPUT) : la cible ci-dessus, +/- 3 dB.
    static constexpr float zoneHalfWidthDb = 3.0f;
    static constexpr float peakCeilingDb = -3.0f;
    static constexpr float maxGainDb = 24.0f;
    static constexpr double maxSeconds = 10.0;
    static constexpr double reliableSeconds = 2.5;

    void prepare (double sampleRate) noexcept;

    // Message thread.
    void start() noexcept { startRequested.store (true); }
    void cancel() noexcept { cancelRequested.store (true); }
    void acknowledge() noexcept;  // succès ou échec lu par l'interface : retour à idle
    void expire() noexcept;       // plus d'audio reçu : l'écoute échoue (rien n'est appliqué)

    // Un cycle est en cours : lancement demandé, écoute, ou message de fin pas encore lu.
    bool isBusy() const noexcept { return startRequested.load() || state.load() != State::idle; }

    State getState() const noexcept { return state.load(); }
    Failure getFailure() const noexcept { return failure.load(); }
    float getResultDb() const noexcept { return resultDb.load(); }
    int getResultCount() const noexcept { return resultCount.load(); }  // +1 à chaque succès (pour ne l'appliquer qu'une fois)
    float getProgress() const noexcept { return progress.load(); }     // 0..1 pendant l'écoute

    // Thread audio. transportKnown = l'hôte donne l'état de lecture ; playing = il joue.
    void process (const float* const* channels, int numChannels, int numSamples, bool transportKnown, bool playing,
                  bool bypassed) noexcept;

private:
    static constexpr int maxBlocks = 1000;  // 10 s de blocs de 10 ms

    void begin() noexcept;
    void endBlock() noexcept;
    void evaluate() noexcept;
    void finish (State result, Failure why, float gain = 0.0f) noexcept;
    float median (const std::array<float, maxBlocks>& values, int count, float fraction) noexcept;
    float activeLevel() noexcept;  // RMS en énergie des blocs actifs (dB), sans le 1 % le plus fort

    std::atomic<bool> startRequested { false }, cancelRequested { false };
    std::atomic<State> state { State::idle };
    std::atomic<Failure> failure { Failure::none };
    std::atomic<float> resultDb { 0.0f }, progress { 0.0f };
    std::atomic<int> resultCount { 0 };

    double sampleRate = 48000.0;
    int blockLength = 480;

    // Bloc en cours.
    int blockFill = 0;
    double blockSquares = 0.0;
    float blockPeak = 0.0f;
    int blockClips = 0;

    // Analyse.
    juce::int64 samplesSeen = 0;
    bool firstBlock = true, wasPlaying = false;
    float floorDb = 0.0f;
    int run = 0, pendingCount = 0;
    std::array<float, 8> pendingRms {}, pendingPeak {};
    std::array<int, 8> pendingClips {};
    int activeCount = 0;
    juce::int64 activeClips = 0;
    std::array<float, maxBlocks> activeRms {}, activePeak {}, scratch {};
    std::array<float, 10> estimates {};
    int estimateCount = 0, blocksSinceEvaluation = 0;
};
