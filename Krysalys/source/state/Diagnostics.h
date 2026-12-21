#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

// Journal de diagnostic pour reproduire un bug dans un hôte (FL Studio...). Développement uniquement :
// actif seulement si la variable d'environnement CHRYSALIS_DIAG donne un chemin de fichier, sinon rien n'est fait.
// Le thread audio ne touche qu'à des compteurs atomiques ; un timer (thread GUI) écrit une ligne d'état dès
// que quelque chose bouge, et les événements (preset, éditeur, focus...) sont écrits au fil de l'eau.
class Diagnostics : private juce::Timer,
                    public juce::AudioProcessorListener
{
public:
    Diagnostics()
    {
        const auto path = juce::SystemStats::getEnvironmentVariable ("CHRYSALIS_DIAG", {});

        if (path.isNotEmpty())
        {
            file = juce::File (path);
            active.store (true);
            event ("--- instance créée, hôte : " + juce::String (juce::PluginHostType().getHostDescription()));
            startTimer (100);
        }
    }

    ~Diagnostics() override
    {
        if (isActive())
            event ("--- instance détruite");
    }

    bool isActive() const noexcept { return active.load (std::memory_order_relaxed); }

    // Pour isoler la cause d'un bug dans l'hôte : CHRYSALIS_LEGACY="load,menu,focus" remet l'ancien
    // comportement de ces parties (chargement de preset, menu, focus clavier). Développement uniquement.
    static bool legacy (const char* part)
    {
        return juce::StringArray::fromTokens (juce::SystemStats::getEnvironmentVariable ("CHRYSALIS_LEGACY", {}), ",", {})
                   .contains (part);
    }

    // Thread audio : quelques compteurs, rien d'autre.
    void audioBlock (int numSamples, float inputPeak, float outputPeak, bool playing) noexcept
    {
        if (! isActive())
            return;

        blocks.fetch_add (1, std::memory_order_relaxed);
        samples.fetch_add ((juce::uint64) numSamples, std::memory_order_relaxed);
        lastBlockSize.store (numSamples, std::memory_order_relaxed);
        isPlaying.store (playing, std::memory_order_relaxed);

        if (inputPeak > inPeak.load (std::memory_order_relaxed))
            inPeak.store (inputPeak, std::memory_order_relaxed);

        if (outputPeak > outPeak.load (std::memory_order_relaxed))
            outPeak.store (outputPeak, std::memory_order_relaxed);
    }

    // Thread GUI : un événement daté.
    void event (const juce::String& text)
    {
        if (! isActive())
            return;

        file.appendText (juce::Time::getCurrentTime().formatted ("%H:%M:%S.") + juce::String (juce::Time::getCurrentTime().getMilliseconds()).paddedLeft ('0', 3)
                         + "  " + text + "\n", false, false, "\n");
    }

    // Changements de paramètres : depuis l'interface (thread GUI) ou depuis l'hôte (thread audio = automation
    // ou valeurs renvoyées par l'hôte). Compteurs seulement.
    void audioProcessorParameterChanged (juce::AudioProcessor*, int, float) override
    {
        if (juce::MessageManager::existsAndIsCurrentThread())
            guiChanges.fetch_add (1, std::memory_order_relaxed);
        else
            hostChanges.fetch_add (1, std::memory_order_relaxed);
    }

    void audioProcessorChanged (juce::AudioProcessor*, const ChangeDetails&) override {}

    void audioProcessorParameterChangeGestureBegin (juce::AudioProcessor*, int) override
    {
        gestures.fetch_add (1, std::memory_order_relaxed);
    }

    // Informations fournies par l'éditeur à chaque ligne d'état : « état stable | compteurs »
    // (seule la partie avant « | » déclenche une nouvelle ligne quand elle change).
    std::function<juce::String()> editorState;

private:
    void timerCallback() override
    {
        const auto b = blocks.load (std::memory_order_relaxed);
        const auto in = inPeak.exchange (0.0f, std::memory_order_relaxed);
        const auto out = outPeak.exchange (0.0f, std::memory_order_relaxed);
        const auto editor = editorState != nullptr ? editorState() : juce::String ("éditeur fermé");

        auto line = "audio " + juce::String (b - lastBlocks) + " blocs/100ms (taille " + juce::String (lastBlockSize.load())
                    + ", lecture " + juce::String (isPlaying.load() ? "oui" : "non") + ")  entrée "
                    + juce::String (juce::Decibels::gainToDecibels (in, -120.0f), 1) + " dB  sortie "
                    + juce::String (juce::Decibels::gainToDecibels (out, -120.0f), 1) + " dB  params gui "
                    + juce::String (guiChanges.load()) + " hôte " + juce::String (hostChanges.load()) + " gestes "
                    + juce::String (gestures.load()) + "  | " + editor;

        // Une ligne seulement quand l'état change (audio qui tourne, son en entrée / en sortie, éditeur)
        // ou toutes les 2 s, pour garder un fichier lisible.
        const auto summary = juce::String (b != lastBlocks ? "A" : "-") + (in > 1.0e-4f ? "I" : "-")
                             + (out > 1.0e-4f ? "O" : "-") + (isPlaying.load() ? "P" : "-")
                             + editor.upToFirstOccurrenceOf ("|", false, false);

        if (summary != lastSummary || ++quietTicks >= 20)
        {
            event (line);
            lastSummary = summary;
            quietTicks = 0;
        }

        lastBlocks = b;
    }

    juce::File file;
    std::atomic<bool> active { false };
    std::atomic<juce::uint64> blocks { 0 }, samples { 0 };
    std::atomic<int> lastBlockSize { 0 };
    std::atomic<bool> isPlaying { false };
    std::atomic<float> inPeak { 0.0f }, outPeak { 0.0f };
    std::atomic<int> guiChanges { 0 }, hostChanges { 0 }, gestures { 0 };

    juce::uint64 lastBlocks = 0;
    juce::String lastSummary;
    int quietTicks = 0;
};
