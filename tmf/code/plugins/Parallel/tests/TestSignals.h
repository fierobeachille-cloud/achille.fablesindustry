#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_dsp/juce_dsp.h>

#include "dsp/core/Svf.h"

#include <cmath>
#include <vector>

// Signaux de test : une « voix » de synthèse (train d'impulsions glottiques à ~150 Hz avec vibrato, trois formants,
// syllabes de 260 ms séparées de 160 ms de silence), calée vers -18 dBFS RMS pendant les syllabes. Pas une vraie voix,
// mais elle a ce qui compte ici : une hauteur, des formants, des attaques et des silences.
namespace TestSignals
{
    inline juce::AudioBuffer<float> voice (double sampleRate, double seconds, int channels = 2, float f0 = 150.0f)
    {
        const auto n = (int) (seconds * sampleRate);
        juce::AudioBuffer<float> buffer (channels, n);
        Svf f1, f2, f3;
        const auto c1 = Svf::coeffs (700.0f, sampleRate, 6.0f), c2 = Svf::coeffs (1200.0f, sampleRate, 8.0f),
                   c3 = Svf::coeffs (2600.0f, sampleRate, 10.0f);
        double phase = 0.0;
        juce::Random random (1234);

        for (int i = 0; i < n; ++i)
        {
            const auto t = (double) i / sampleRate;
            const auto f = f0 * (1.0 + 0.01 * std::sin (2.0 * juce::MathConstants<double>::pi * 5.5 * t));
            phase += f / sampleRate;
            float pulse = 0.0f;

            if (phase >= 1.0)
            {
                phase -= 1.0;
                pulse = 1.0f;
            }

            const auto source = pulse + 0.02f * (random.nextFloat() * 2.0f - 1.0f);
            float h = 0.0f;
            const auto b1 = [&] (Svf& s, const Svf::Coeffs& c) { const auto lp = s.process (source, c, h); return (source - lp - h) / c.k; };
            auto y = 1.0f * b1 (f1, c1) + 0.6f * b1 (f2, c2) + 0.3f * b1 (f3, c3);

            // Syllabes : 260 ms de son (attaque 10 ms, chute 40 ms), 160 ms de silence.
            const auto cycle = std::fmod (t, 0.42);
            float env = 0.0f;

            if (cycle < 0.26)
                env = (float) juce::jmin (1.0, cycle / 0.01) * (float) juce::jmin (1.0, (0.26 - cycle) / 0.04);

            for (int c = 0; c < channels; ++c)
                buffer.setSample (c, i, y * env);
        }

        // Calage : -18 dBFS RMS sur les parties sonores (≈ -20 dBFS sur l'ensemble).
        const auto rms = buffer.getRMSLevel (0, 0, n);

        if (rms > 0.0f)
            buffer.applyGain (juce::Decibels::decibelsToGain (-20.0f) / rms);

        return buffer;
    }

    inline float rmsDb (const juce::AudioBuffer<float>& b, int start = 0, int length = -1)
    {
        if (length < 0)
            length = b.getNumSamples() - start;

        double sum = 0.0;

        for (int c = 0; c < b.getNumChannels(); ++c)
            for (int i = start; i < start + length; ++i)
                sum += (double) b.getSample (c, i) * b.getSample (c, i);

        const auto rms = std::sqrt (sum / juce::jmax (1, length * b.getNumChannels()));
        return juce::Decibels::gainToDecibels ((float) rms, -200.0f);
    }

    // Part de l'énergie au-dessus de splitHz (filtre passe-haut 2 pôles), en dB relatifs à l'énergie totale.
    inline float highShareDb (const juce::AudioBuffer<float>& b, double sampleRate, float splitHz)
    {
        Svf hp;
        const auto c = Svf::coeffs (splitHz, sampleRate);
        double total = 0.0, high = 0.0;

        for (int i = 0; i < b.getNumSamples(); ++i)
        {
            const auto x = b.getSample (0, i);
            const auto h = hp.highPass (x, c);
            total += (double) x * x;
            high += (double) h * h;
        }

        return total > 0.0 ? (float) (10.0 * std::log10 (juce::jmax (1.0e-20, high / total))) : -200.0f;
    }

    // Centre de gravité spectral moyen (Hz), par trames de 2048 (FFT de JUCE).
    inline float centroidHz (const juce::AudioBuffer<float>& b, double sampleRate)
    {
        constexpr int order = 11, size = 1 << order;
        juce::dsp::FFT fft (order);
        std::vector<float> frame ((size_t) size * 2);
        double weighted = 0.0, total = 0.0;

        for (int start = 0; start + size <= b.getNumSamples(); start += size / 2)
        {
            std::fill (frame.begin(), frame.end(), 0.0f);

            for (int i = 0; i < size; ++i)
                frame[(size_t) i] = b.getSample (0, start + i) * (0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) i / (float) size));

            fft.performFrequencyOnlyForwardTransform (frame.data(), true);

            for (int k = 1; k < size / 2; ++k)
            {
                const auto m = (double) frame[(size_t) k] * frame[(size_t) k];
                weighted += m * k * sampleRate / size;
                total += m;
            }
        }

        return total > 0.0 ? (float) (weighted / total) : 0.0f;
    }

    inline bool allFinite (const juce::AudioBuffer<float>& b)
    {
        for (int c = 0; c < b.getNumChannels(); ++c)
            for (int i = 0; i < b.getNumSamples(); ++i)
                if (! std::isfinite (b.getSample (c, i)))
                    return false;

        return true;
    }

    // Plus grand saut entre deux échantillons consécutifs (détecte les clics).
    inline float maxStep (const juce::AudioBuffer<float>& b, int start = 1)
    {
        float m = 0.0f;

        for (int c = 0; c < b.getNumChannels(); ++c)
            for (int i = juce::jmax (1, start); i < b.getNumSamples(); ++i)
                m = juce::jmax (m, std::abs (b.getSample (c, i) - b.getSample (c, i - 1)));

        return m;
    }
}
