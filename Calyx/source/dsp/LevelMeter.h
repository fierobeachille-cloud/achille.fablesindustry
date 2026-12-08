#pragma once

#include <juce_core/juce_core.h>

#include <array>
#include <atomic>
#include <cmath>

// Meter (fiche § 09) : OUT mesuré sur ce qui part vers l'hôte (après OUTPUT et après BYPASS), IN après INPUT.
// - Peak : crête d'échantillon (sample peak, pas true peak), par canal ; l'interface la lit et la remet à zéro.
// - RMS : fenêtre glissante de 300 ms (30 tranches de 10 ms), en dBFS RMS (pas de LUFS), par canal.
// - Over : un échantillon au-dessus de 0 dBFS ; reste allumé jusqu'à ce que l'interface le lise.
// Thread audio : quelques additions par échantillon, aucune allocation après prepare(). Lecture par atomiques.
class LevelMeter
{
public:
    static constexpr int slices = 30;  // 30 x 10 ms = 300 ms

    void prepare (double sampleRate, int channels) noexcept
    {
        sliceLength = juce::jmax (1, juce::roundToInt (0.01 * sampleRate));
        numChannels = juce::jlimit (1, 2, channels);
        reset();
    }

    void reset() noexcept
    {
        for (auto& ch : state)
        {
            ch.sums.fill (0.0);
            ch.total = 0.0;
            ch.current = 0.0;
        }

        sliceFill = 0;
        slice = 0;

        for (int c = 0; c < 2; ++c)
        {
            peaks[(size_t) c].store (0.0f);
            rms[(size_t) c].store (0.0f);
        }

        over.store (false);
    }

    // gain : appliqué à la mesure seulement (meter IN : le niveau après INPUT, sans toucher au signal).
    void process (const float* const* channels, int channelCount, int numSamples, float gain = 1.0f) noexcept
    {
        const auto n = juce::jmin (numChannels, channelCount);
        std::array<float, 2> blockPeak {};

        for (int i = 0; i < numSamples; ++i)
        {
            for (int c = 0; c < n; ++c)
            {
                const auto x = channels[c][i] * gain;
                blockPeak[(size_t) c] = juce::jmax (blockPeak[(size_t) c], std::abs (x));
                state[(size_t) c].current += (double) x * x;
            }

            if (++sliceFill >= sliceLength)
                endSlice (n);
        }

        for (int c = 0; c < n; ++c)
        {
            auto previous = peaks[(size_t) c].load();

            while (blockPeak[(size_t) c] > previous && ! peaks[(size_t) c].compare_exchange_weak (previous, blockPeak[(size_t) c])) {}

            if (blockPeak[(size_t) c] > 1.0f)
                over.store (true);
        }
    }

    // Interface (message thread).
    int getNumChannels() const noexcept { return numChannels; }
    float takePeak (int channel) noexcept { return peaks[(size_t) channel].exchange (0.0f); }
    float getRms (int channel) const noexcept { return rms[(size_t) channel].load(); }
    bool takeOver() noexcept { return over.exchange (false); }

private:
    void endSlice (int n) noexcept
    {
        for (int c = 0; c < n; ++c)
        {
            auto& ch = state[(size_t) c];
            ch.total += ch.current - ch.sums[(size_t) slice];
            ch.sums[(size_t) slice] = ch.current;
            ch.current = 0.0;
            rms[(size_t) c].store ((float) std::sqrt (juce::jmax (0.0, ch.total) / (double) (slices * sliceLength)));
        }

        sliceFill = 0;
        slice = (slice + 1) % slices;

        // Recalcul exact une fois par tour (évite que les arrondis s'accumulent dans la somme glissante).
        if (slice == 0)
            for (int c = 0; c < n; ++c)
            {
                double sum = 0.0;

                for (const auto s : state[(size_t) c].sums)
                    sum += s;

                state[(size_t) c].total = sum;
            }
    }

    struct Channel
    {
        std::array<double, slices> sums {};
        double total = 0.0, current = 0.0;
    };

    std::array<Channel, 2> state;
    int sliceLength = 480, sliceFill = 0, slice = 0, numChannels = 2;
    std::array<std::atomic<float>, 2> peaks {}, rms {};
    std::atomic<bool> over { false };
};
