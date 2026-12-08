#pragma once

#include <juce_audio_basics/juce_audio_basics.h>

// Tampon circulaire de capture, partagé par les effets qui rejouent le passé récent (brief v9 §16.3) : HalfTime
// aujourd'hui, puis Reverse, Granular et Pitch Shift. Il sert aussi de ligne à retard (Delay, puis Flanger, Doubler,
// Vibrato) : lire l'écho, écrire l'entrée plus le feedback, avancer. On écrit l'échantillon présent de chaque canal, on lit à une
// distance (retard) du présent, entière ou interpolée (Hermite 4 points), puis on avance d'un échantillon.
// Taille en puissance de deux (masque au lieu de modulo). Tout est alloué dans prepare().
class CaptureBuffer
{
public:
    void prepare (int numChannels, int minimumFrames)
    {
        size = juce::nextPowerOfTwo (juce::jmax (16, minimumFrames));
        mask = size - 1;
        data.setSize (juce::jmax (1, numChannels), size);
        reset();
    }

    void reset() noexcept
    {
        data.clear();
        writePos = 0;
    }

    int capacity() const noexcept { return size; }
    int getNumChannels() const noexcept { return data.getNumChannels(); }

    // Retard minimal d'une lecture interpolée : elle lit deux échantillons « après » la position demandée.
    static constexpr double minimumHermiteDelay = 3.0;

    // Écrit l'échantillon présent (retard 0) d'un canal.
    void write (int channel, float value) noexcept { data.getWritePointer (channel)[writePos] = value; }

    // Passe à l'échantillon suivant (après avoir écrit tous les canaux).
    void advance() noexcept { writePos = (writePos + 1) & mask; }

    // Lecture à un retard entier (0 = présent).
    float read (int channel, int delay) const noexcept
    {
        return data.getReadPointer (channel)[(writePos - delay) & mask];
    }

    // Lecture interpolée à un retard fractionnaire (>= minimumHermiteDelay).
    float readHermite (int channel, double delay) const noexcept
    {
        const auto position = (double) writePos - delay;
        const auto floorPos = std::floor (position);
        const auto index = (int) floorPos;
        const auto frac = (float) (position - floorPos);
        const auto* d = data.getReadPointer (channel);

        const auto x0 = d[(index - 1) & mask], x1 = d[index & mask], x2 = d[(index + 1) & mask], x3 = d[(index + 2) & mask];
        const auto c1 = 0.5f * (x2 - x0);
        const auto c2 = x0 - 2.5f * x1 + 2.0f * x2 - 0.5f * x3;
        const auto c3 = 0.5f * (x3 - x0) + 1.5f * (x1 - x2);
        return ((c3 * frac + c2) * frac + c1) * frac + x1;
    }

private:
    juce::AudioBuffer<float> data;
    int size = 16, mask = 15, writePos = 0;
};
