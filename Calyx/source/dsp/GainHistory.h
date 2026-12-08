#pragma once

#include <juce_core/juce_core.h>

#include <array>
#include <atomic>
#include <cmath>

// Série temporelle de l'écran de gain (interface V2) : une colonne toutes les 10 ms, avec la réduction de gain la plus
// forte de la tranche (dB, positive) et la crête de sortie (linéaire). Thread audio : write() par morceau traité, aucune
// allocation, aucun lock (file à un producteur et un consommateur). Interface : read() vide la file.
class GainHistory
{
public:
    struct Column
    {
        float reductionDb = 0.0f, outputPeak = 0.0f;
    };

    static constexpr int capacity = 1024;  // ~10 s de colonnes : l'interface peut rester cachée sans rien perdre d'utile
    static constexpr double columnSeconds = 0.01;

    void prepare (double sampleRate) noexcept
    {
        columnLength = juce::jmax (1, juce::roundToInt (columnSeconds * sampleRate));
        reset();
    }

    void reset() noexcept
    {
        filled = 0;
        pending = {};
        readIndex.store (writeIndex.load (std::memory_order_acquire), std::memory_order_release);
    }

    // Thread audio : un morceau de numSamples échantillons dont la réduction (moyenne du morceau) vaut reductionDb.
    void write (float reductionDb, const float* const* channels, int numChannels, int numSamples) noexcept
    {
        for (int start = 0; start < numSamples;)
        {
            const auto length = juce::jmin (columnLength - filled, numSamples - start);
            pending.reductionDb = juce::jmax (pending.reductionDb, reductionDb);

            for (int c = 0; c < numChannels; ++c)
                for (int i = start; i < start + length; ++i)
                    pending.outputPeak = juce::jmax (pending.outputPeak, std::abs (channels[c][i]));

            filled += length;
            start += length;

            if (filled >= columnLength)
            {
                push (pending);
                pending = {};
                filled = 0;
            }
        }
    }

    // Interface : appelle f (Column) pour chaque colonne arrivée depuis le dernier appel, dans l'ordre.
    template <typename Function>
    int read (Function&& f) noexcept
    {
        const auto end = writeIndex.load (std::memory_order_acquire);
        auto index = readIndex.load (std::memory_order_relaxed);
        int count = 0;

        // Trop en retard (fenêtre cachée longtemps) : seules les colonnes les plus récentes comptent.
        if (end - index > (unsigned) capacity)
            index = end - (unsigned) capacity;

        for (; index != end; ++index, ++count)
            f (columns[index % capacity]);

        readIndex.store (index, std::memory_order_release);
        return count;
    }

private:
    void push (Column column) noexcept
    {
        const auto index = writeIndex.load (std::memory_order_relaxed);
        columns[index % capacity] = column;
        writeIndex.store (index + 1, std::memory_order_release);
    }

    std::array<Column, capacity> columns {};
    std::atomic<unsigned> writeIndex { 0 }, readIndex { 0 };
    Column pending;
    int columnLength = 480, filled = 0;
};
