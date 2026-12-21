#pragma once

#include <juce_audio_basics/juce_audio_basics.h>

#include <array>
#include <atomic>

// Waveforms LED (Suite 3, CLAUDE.md étape 3) : le thread audio réduit l'entrée et la sortie en colonnes (min / max
// sur ~6 ms) dans un anneau sans verrou ; l'interface lit les dernières colonnes à chaque image.
// Entrée = signal d'entrée retardé de la latence du plugin (celui du bypass) : les deux lignes restent alignées, et en
// bypass la sortie reprend exactement la ligne d'entrée. Éteint tant que l'interface ne le demande pas : aucun calcul.
class WaveformTap
{
public:
    static constexpr int columnsPerWindow = 512;  // fenêtre visible : ~3 s
    static constexpr double windowSeconds = 3.0;
    static constexpr int ringSize = 1024;         // > 2 fenêtres : l'interface ne lit jamais une colonne en cours

    struct Column
    {
        float inMin = 0.0f, inMax = 0.0f, outMin = 0.0f, outMax = 0.0f;
        float diffMin = 0.0f, diffMax = 0.0f;  // sortie - entrée, échantillon par échantillon (Suite 6)
    };

    void prepare (double sampleRate) noexcept
    {
        samplesPerColumn = juce::jmax (1, juce::roundToInt (sampleRate * windowSeconds / columnsPerWindow));
        resetAccumulator();
    }

    // Interface : allume ou éteint la capture (la bande est visible ou non).
    void setEnabled (bool shouldCapture) noexcept { enabled.store (shouldCapture, std::memory_order_relaxed); }
    bool isEnabled() const noexcept { return enabled.load (std::memory_order_relaxed); }

    // Thread audio : un morceau d'entrée (dry retardé) et la sortie correspondante, de même longueur.
    void push (const juce::AudioBuffer<float>& input, int inputChannels,
               const juce::AudioBuffer<float>& output, int outputChannels, int numSamples) noexcept
    {
        if (! enabled.load (std::memory_order_relaxed))
        {
            if (counted > 0)
                resetAccumulator();

            return;
        }

        for (int start = 0; start < numSamples;)
        {
            const auto length = juce::jmin (numSamples - start, samplesPerColumn - counted);
            accumulate (input, inputChannels, start, length, current.inMin, current.inMax);
            accumulate (output, outputChannels, start, length, current.outMin, current.outMax);
            accumulateDifference (input, inputChannels, output, outputChannels, start, length);
            counted += length;
            start += length;

            if (counted == samplesPerColumn)
            {
                const auto index = written.load (std::memory_order_relaxed);
                auto& slot = ring[(size_t) (index % ringSize)];
                slot.inMin.store (current.inMin, std::memory_order_relaxed);
                slot.inMax.store (current.inMax, std::memory_order_relaxed);
                slot.outMin.store (current.outMin, std::memory_order_relaxed);
                slot.outMax.store (current.outMax, std::memory_order_relaxed);
                slot.diffMin.store (current.diffMin, std::memory_order_relaxed);
                slot.diffMax.store (current.diffMax, std::memory_order_relaxed);
                written.store (index + 1, std::memory_order_release);
                resetAccumulator();
            }
        }
    }

    // Interface : nombre total de colonnes écrites, et lecture d'une colonne (index < getWritten()).
    juce::uint64 getWritten() const noexcept { return written.load (std::memory_order_acquire); }

    Column read (juce::uint64 index) const noexcept
    {
        const auto& slot = ring[(size_t) (index % ringSize)];
        return { slot.inMin.load (std::memory_order_relaxed), slot.inMax.load (std::memory_order_relaxed),
                 slot.outMin.load (std::memory_order_relaxed), slot.outMax.load (std::memory_order_relaxed),
                 slot.diffMin.load (std::memory_order_relaxed), slot.diffMax.load (std::memory_order_relaxed) };
    }

    int getSamplesPerColumn() const noexcept { return samplesPerColumn; }

private:
    struct AtomicColumn
    {
        std::atomic<float> inMin { 0.0f }, inMax { 0.0f }, outMin { 0.0f }, outMax { 0.0f };
        std::atomic<float> diffMin { 0.0f }, diffMax { 0.0f };
    };

    static void accumulate (const juce::AudioBuffer<float>& buffer, int channels, int start, int length,
                            float& lo, float& hi) noexcept
    {
        for (int ch = 0; ch < juce::jmin (channels, buffer.getNumChannels()); ++ch)
        {
            const auto range = juce::FloatVectorOperations::findMinAndMax (buffer.getReadPointer (ch, start), length);
            lo = juce::jmin (lo, range.getStart());
            hi = juce::jmax (hi, range.getEnd());
        }
    }

    void accumulateDifference (const juce::AudioBuffer<float>& input, int inputChannels,
                               const juce::AudioBuffer<float>& output, int outputChannels, int start, int length) noexcept
    {
        const auto channels = juce::jmin (inputChannels, outputChannels, input.getNumChannels(), output.getNumChannels());

        for (int ch = 0; ch < channels; ++ch)
        {
            const auto* in = input.getReadPointer (ch, start);
            const auto* out = output.getReadPointer (ch, start);

            for (int i = 0; i < length; ++i)
            {
                const auto d = out[i] - in[i];
                current.diffMin = juce::jmin (current.diffMin, d);
                current.diffMax = juce::jmax (current.diffMax, d);
            }
        }
    }

    void resetAccumulator() noexcept
    {
        current = {};
        counted = 0;
    }

    std::array<AtomicColumn, ringSize> ring;
    std::atomic<juce::uint64> written { 0 };
    std::atomic<bool> enabled { false };
    Column current;
    int samplesPerColumn = 281, counted = 0;
};
