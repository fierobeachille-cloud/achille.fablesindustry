#pragma once

#include <juce_audio_basics/juce_audio_basics.h>

// Retard fixe d'un nombre entier d'échantillons, traité par blocs (copies mémoire, aucun calcul par échantillon).
// Sert à aligner le signal dry sur la latence d'un module ou du rack. Tout est alloué dans prepare().
class FixedDelay
{
public:
    void prepare (int numChannels, int maxBlockSize, int delaySamples)
    {
        delay = juce::jmax (0, delaySamples);
        size = delay + juce::jmax (1, maxBlockSize);
        ring.setSize (juce::jmax (1, numChannels), size);
        reset();
    }

    void reset() noexcept
    {
        ring.clear();
        writePos = 0;
    }

    int getDelay() const noexcept { return delay; }

    // out = in retardé (in et out peuvent être le même tableau). Appeler pour chaque canal, puis advance().
    void process (int channel, const float* in, float* out, int numSamples) noexcept
    {
        jassert (numSamples <= size - delay);

        if (delay == 0)
        {
            if (in != out)
                juce::FloatVectorOperations::copy (out, in, numSamples);

            return;
        }

        auto* data = ring.getWritePointer (channel);

        // L'entrée d'abord (l'anneau contient retard + bloc : rien d'utile n'est écrasé), puis la sortie.
        copyIn (data, in, writePos, numSamples);
        copyOut (data, out, (writePos + size - delay) % size, numSamples);
    }

    void advance (int numSamples) noexcept
    {
        if (delay > 0)
            writePos = (writePos + numSamples) % size;
    }

private:
    void copyIn (float* data, const float* in, int position, int numSamples) noexcept
    {
        const auto first = juce::jmin (numSamples, size - position);
        juce::FloatVectorOperations::copy (data + position, in, first);

        if (first < numSamples)
            juce::FloatVectorOperations::copy (data, in + first, numSamples - first);
    }

    void copyOut (const float* data, float* out, int position, int numSamples) noexcept
    {
        const auto first = juce::jmin (numSamples, size - position);
        juce::FloatVectorOperations::copy (out, data + position, first);

        if (first < numSamples)
            juce::FloatVectorOperations::copy (out + first, data, numSamples - first);
    }

    juce::AudioBuffer<float> ring;
    int delay = 0, size = 1, writePos = 0;
};
