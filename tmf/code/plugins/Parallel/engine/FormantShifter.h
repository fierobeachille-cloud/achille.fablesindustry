#pragma once

#include <juce_dsp/juce_dsp.h>

#include <array>
#include <memory>
#include <vector>

// Déplacement de formants (brief §2.2 et §3 : Doubler Character, FORMANT du Pitch). CAPACITÉ ABSENTE DE CHRYSALIS :
// nouveau code écrit pour PARALLEL, à verser dans le moteur partagé de Chrysalis (source/dsp/core) quand Chrysalis en aura
// besoin (voir docs/README_CHRYSALIS_REUSE.md). Ce n'est pas un moteur Chrysalis.
//
// Principe (théorie publiée : enveloppe spectrale par cepstre, Oppenheim & Schafer ; « spectral envelope warping »,
// Röbel & Rodet, DAFx 2005) : analyse court terme (fenêtre de Hann, recouvrement 75 %), enveloppe spectrale du signal
// par liftrage du cepstre (on garde les quéfrences sous ~0,9 ms : l'enveloppe, pas les harmoniques), puis chaque raie
// est multipliée par E(f / a) / E(f) : l'enveloppe (les formants) glisse d'un facteur a = 2^(demi-tons / 12), la hauteur
// (les harmoniques) ne bouge pas. Correction bornée à ±18 dB (jamais d'aigus qui explosent dans le bruit).
// À 0 demi-ton : le spectre n'est pas touché, la reconstruction est exacte (seulement retardée).
//
// Latence : une fenêtre (512 échantillons à 44,1 / 48 kHz, 1024 à 88,2 / 96 kHz, 2048 au-delà), soit ~10,7 ms. Elle n'est
// PAS déclarée à l'hôte : les branches qui l'utilisent (octaves, doublage) sont déjà des échos courts ; le rack la décompte
// du retard du Doubler en mode Character.
class FormantShifter
{
public:
    void prepare (double sampleRate, int numChannelsToUse)
    {
        numChannels = juce::jlimit (1, 2, numChannelsToUse);
        order = sampleRate <= 50000.0 ? 9 : (sampleRate <= 100000.0 ? 10 : 11);
        size = 1 << order;
        hop = size / 4;
        bins = size / 2 + 1;
        lifterLength = juce::jlimit (8, size / 4, (int) std::round (0.0009 * sampleRate));
        fft = std::make_unique<juce::dsp::FFT> (order);

        window.resize ((size_t) size);

        for (int n = 0; n < size; ++n)
            window[(size_t) n] = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) n / (float) size);

        // Hann² à 75 % de recouvrement : somme constante 1,5.
        olaScale = 1.0f / 1.5f;

        for (auto& ch : channels)
        {
            ch.input.assign ((size_t) size, 0.0f);
            ch.output.assign ((size_t) size, 0.0f);
            ch.spectrum.assign ((size_t) size * 2, 0.0f);
            ch.cepstrum.assign ((size_t) size * 2, 0.0f);
            ch.envelope.assign ((size_t) bins, 0.0f);
        }

        reset();
    }

    void reset() noexcept
    {
        for (auto& ch : channels)
        {
            std::fill (ch.input.begin(), ch.input.end(), 0.0f);
            std::fill (ch.output.begin(), ch.output.end(), 0.0f);
            ch.currentSemitones = ch.targetSemitones;
        }

        position = 0;
        hopCounter = 0;
    }

    int getLatencySamples() const noexcept { return size; }

    // Décalage des formants (demi-tons, + = vers l'aigu) pour un canal. Glisse d'une trame à l'autre.
    void setShiftSemitones (int channel, float semitones) noexcept
    {
        if (channel >= 0 && channel < 2)
            channels[(size_t) channel].targetSemitones = juce::jlimit (-maxSemitones, maxSemitones, semitones);
    }

    static constexpr float maxSemitones = 12.0f;

    // Traite en place. Canaux : 1 ou 2 (au-delà : ignorés).
    void process (float* const* data, int numChans, int numSamples) noexcept
    {
        const auto chans = juce::jmin (numChans, numChannels);

        for (int i = 0; i < numSamples; ++i)
        {
            for (int c = 0; c < chans; ++c)
            {
                auto& ch = channels[(size_t) c];
                ch.input[(size_t) position] = data[c][i];
                data[c][i] = ch.output[(size_t) position];
                ch.output[(size_t) position] = 0.0f;
            }

            position = (position + 1) & (size - 1);

            if (++hopCounter >= hop)
            {
                hopCounter = 0;

                for (int c = 0; c < chans; ++c)
                    processFrame (channels[(size_t) c]);
            }
        }
    }

private:
    struct Channel
    {
        std::vector<float> input, output, spectrum, cepstrum, envelope;
        float targetSemitones = 0.0f, currentSemitones = 0.0f;
    };

    void processFrame (Channel& ch) noexcept
    {
        // Trame : les « size » derniers échantillons, dans l'ordre (le plus ancien est à « position »).
        auto* frame = ch.spectrum.data();

        for (int n = 0; n < size; ++n)
            frame[n] = ch.input[(size_t) ((position + n) & (size - 1))] * window[(size_t) n];

        // Glissement du décalage : au plus 1,5 demi-ton par trame (~2,7 ms) : un balayage du knob reste lisse.
        ch.currentSemitones += juce::jlimit (-1.5f, 1.5f, ch.targetSemitones - ch.currentSemitones);

        if (std::abs (ch.currentSemitones) > 0.005f)
            shiftEnvelope (ch, frame);

        // Recouvrement-addition : la trame repart à la position courante (elle sortira sur les « size » prochains
        // échantillons), avec la fenêtre de synthèse.
        for (int n = 0; n < size; ++n)
            ch.output[(size_t) ((position + n) & (size - 1))] += frame[n] * window[(size_t) n] * olaScale;
    }

    void shiftEnvelope (Channel& ch, float* frame) noexcept
    {
        fft->performRealOnlyForwardTransform (frame, true);

        // Log-amplitude puis cepstre réel.
        auto* cep = ch.cepstrum.data();
        std::fill (ch.cepstrum.begin(), ch.cepstrum.end(), 0.0f);

        for (int k = 0; k < bins; ++k)
        {
            const auto re = frame[2 * k], im = frame[2 * k + 1];
            cep[2 * k] = 0.5f * std::log (re * re + im * im + 1.0e-18f);
        }

        fft->performRealOnlyInverseTransform (cep);

        // Liftrage : seules les basses quéfrences (l'enveloppe) restent ; fenêtre douce sur les derniers coefficients.
        for (int n = 1; n < size; ++n)
        {
            const auto q = juce::jmin (n, size - n);
            float w = 0.0f;

            if (q < lifterLength)
                w = 1.0f;
            else if (q < lifterLength + 4)
                w = 0.5f + 0.5f * std::cos (juce::MathConstants<float>::pi * (float) (q - lifterLength + 1) / 5.0f);

            cep[n] *= w;
        }

        // Retour en fréquence (la normalisation de l'inverse est compensée par l'aller) : enveloppe log E(k).
        std::fill (cep + size, cep + 2 * size, 0.0f);
        fft->performRealOnlyForwardTransform (cep, true);

        for (int k = 0; k < bins; ++k)
            ch.envelope[(size_t) k] = cep[2 * k];

        // Chaque raie reçoit exp (E(k / a) - E(k)), bornée à ±18 dB.
        const auto inverseRatio = std::exp2 (-ch.currentSemitones / 12.0f);
        constexpr float maxLogGain = 2.0723f;  // ln (10^(18 / 20))

        for (int k = 0; k < bins; ++k)
        {
            const auto source = (float) k * inverseRatio;
            const auto k0 = juce::jmin ((int) source, bins - 1);
            const auto k1 = juce::jmin (k0 + 1, bins - 1);
            const auto t = source - (float) k0;
            const auto warped = source >= (float) (bins - 1) ? ch.envelope[(size_t) (bins - 1)]
                                                             : ch.envelope[(size_t) k0] + t * (ch.envelope[(size_t) k1] - ch.envelope[(size_t) k0]);
            const auto gain = std::exp (juce::jlimit (-maxLogGain, maxLogGain, warped - ch.envelope[(size_t) k]));
            frame[2 * k] *= gain;
            frame[2 * k + 1] *= gain;
        }

        fft->performRealOnlyInverseTransform (frame);
    }

    std::unique_ptr<juce::dsp::FFT> fft;
    std::vector<float> window;
    std::array<Channel, 2> channels;
    int numChannels = 2, order = 9, size = 512, hop = 128, bins = 257, lifterLength = 43;
    int position = 0, hopCounter = 0;
    float olaScale = 1.0f;
};
