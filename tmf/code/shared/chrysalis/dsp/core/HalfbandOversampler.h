#pragma once

#include <juce_dsp/juce_dsp.h>

#include <vector>

// Suréchantillonnage 2x par filtres demi-bande FIR (Suite 1, CPU). Même filtre que juce::dsp::Oversampling<float>
// réglé en (1 étage, filterHalfBandFIREquiripple, qualité normale, latence entière) : mêmes coefficients (conçus par
// juce::dsp::FilterDesign avec les mêmes réglages), mêmes sommes dans le même ordre, même retard fractionnaire de
// Thiran pour arrondir la latence. Le résultat est donc le même ; seule la mémoire change.
// La version JUCE décale toute sa mémoire de filtre d'un cran à chaque échantillon (une boucle de N copies par
// échantillon). Ici, l'historique est un anneau doublé : la fenêtre utile est toujours contiguë, sans aucun décalage.
// Les filtres demi-bande n'utilisent qu'un échantillon sur deux de leur mémoire : on ne garde que ceux-là.
// Tout est alloué dans prepare().
class HalfbandOversampler
{
public:
    static constexpr size_t factor = 2;

    void prepare (size_t numChannels, size_t maxBlockSize)
    {
        // Réglages de juce::dsp::Oversampling pour le premier étage en qualité normale.
        firUp = *juce::dsp::FilterDesign<float>::designFIRLowpassHalfBandEquirippleMethod (0.12f * 0.5f, -70.0f);
        firDown = *juce::dsp::FilterDesign<float>::designFIRLowpassHalfBandEquirippleMethod (0.15f * 0.5f, -60.0f);

        upN = firUp.getFilterOrder() + 1;
        downN = firDown.getFilterOrder() + 1;
        // Demi-bande de JUCE : ordre 4m + 2, donc N impair et seuls les indices pairs de la mémoire comptent.
        jassert (upN % 4 == 3 && downN % 4 == 3);

        upTaps = (upN + 1) / 2;
        downTaps = (downN + 1) / 2;
        downDiv4 = (downN / 2) / 2;

        channels = numChannels;
        up.assign (channels, {});
        down.assign (channels, {});

        for (size_t ch = 0; ch < channels; ++ch)
        {
            up[ch].history.assign (2 * upTaps, 0.0f);
            down[ch].history.assign (2 * downTaps, 0.0f);
            down[ch].odd.assign (downDiv4 + 1, 0.0f);
        }

        buffer.setSize ((int) channels, (int) (maxBlockSize * factor), false, false, true);

        // Latence entière : comme juce::dsp::Oversampling (updateDelayLine), un retard de Thiran complète la partie
        // fractionnaire.
        latency = (float) (firUp.getFilterOrder() + firDown.getFilterOrder()) * 0.5f / 2.0f;
        fractionalDelay = 1.0f - (latency - std::floor (latency));

        if (juce::approximatelyEqual (fractionalDelay, 1.0f))
            fractionalDelay = 0.0f;
        else if (fractionalDelay < 0.618f)
            fractionalDelay += 1.0f;

        delay.prepare ({ 0.0, (juce::uint32) maxBlockSize, (juce::uint32) channels });
        delay.setDelay (fractionalDelay);
        reset();
    }

    void reset() noexcept
    {
        for (auto& s : up)
        {
            std::fill (s.history.begin(), s.history.end(), 0.0f);
            s.pos = 0;
        }

        for (auto& s : down)
        {
            std::fill (s.history.begin(), s.history.end(), 0.0f);
            std::fill (s.odd.begin(), s.odd.end(), 0.0f);
            s.pos = 0;
            s.oddPos = 0;
        }

        buffer.clear();
        delay.reset();
    }

    float getLatencyInSamples() const noexcept { return latency + fractionalDelay; }

    juce::dsp::AudioBlock<float> processSamplesUp (const juce::dsp::AudioBlock<float>& input) noexcept
    {
        const auto* fir = firUp.getRawCoefficients();
        const auto halfN = upN / 2;
        const auto numSamples = input.getNumSamples();
        const auto numChannels = juce::jmin (input.getNumChannels(), channels);

        for (size_t ch = 0; ch < numChannels; ++ch)
        {
            auto& st = up[ch];
            auto* out = buffer.getWritePointer ((int) ch);
            const auto* in = input.getChannelPointer (ch);
            auto* hist = st.history.data();

            for (size_t i = 0; i < numSamples; ++i)
            {
                // Fenêtre w[0..taps-1], de la plus ancienne à la plus récente (w[j] = buf[2j] de la version JUCE).
                push (hist, st.pos, upTaps, 2.0f * in[i]);
                const auto* w = hist + st.pos;

                auto sum = 0.0f;

                for (size_t k = 0; k < halfN; k += 2)
                    sum += (w[k / 2] + w[upTaps - 1 - k / 2]) * fir[k];

                out[i << 1] = sum;
                out[(i << 1) + 1] = w[(halfN + 1) / 2] * fir[halfN];
            }
        }

        return juce::dsp::AudioBlock<float> (buffer).getSubsetChannelBlock (0, numChannels).getSubBlock (0, numSamples * factor);
    }

    void processSamplesDown (juce::dsp::AudioBlock<float>& output) noexcept
    {
        const auto* fir = firDown.getRawCoefficients();
        const auto halfN = downN / 2;
        const auto numSamples = output.getNumSamples();
        const auto numChannels = juce::jmin (output.getNumChannels(), channels);

        for (size_t ch = 0; ch < numChannels; ++ch)
        {
            auto& st = down[ch];
            const auto* in = buffer.getReadPointer ((int) ch);
            auto* out = output.getChannelPointer (ch);
            auto* hist = st.history.data();
            auto oddPos = st.oddPos;

            for (size_t i = 0; i < numSamples; ++i)
            {
                push (hist, st.pos, downTaps, in[i << 1]);
                const auto* w = hist + st.pos;

                auto sum = 0.0f;

                for (size_t k = 0; k < halfN; k += 2)
                    sum += (w[k / 2] + w[downTaps - 1 - k / 2]) * fir[k];

                sum += st.odd[oddPos] * fir[halfN];
                st.odd[oddPos] = in[(i << 1) + 1];
                out[i] = sum;

                oddPos = (oddPos == 0 ? downDiv4 : oddPos - 1);
            }

            st.oddPos = oddPos;
        }

        if (fractionalDelay > 0.0f)
        {
            auto block = output.getSubsetChannelBlock (0, numChannels);
            delay.process (juce::dsp::ProcessContextReplacing<float> (block));
        }
    }

private:
    struct UpState
    {
        std::vector<float> history;  // anneau doublé : 2 x taps
        size_t pos = 0;
    };

    struct DownState
    {
        std::vector<float> history, odd;
        size_t pos = 0, oddPos = 0;
    };

    // Anneau doublé : chaque échantillon est écrit deux fois (pos et pos + taps). Après l'écriture, la fenêtre
    // hist[pos .. pos + taps - 1] va de la plus ancienne valeur à la plus récente.
    static void push (float* hist, size_t& pos, size_t taps, float value) noexcept
    {
        hist[pos] = value;
        hist[pos + taps] = value;
        pos = (pos + 1 == taps ? 0 : pos + 1);
    }

    juce::dsp::FIR::Coefficients<float> firUp, firDown;
    size_t upN = 1, downN = 1, upTaps = 1, downTaps = 1, downDiv4 = 0, channels = 0;
    std::vector<UpState> up;
    std::vector<DownState> down;
    juce::AudioBuffer<float> buffer;
    juce::dsp::DelayLine<float, juce::dsp::DelayLineInterpolationTypes::Thiran> delay { 8 };
    float latency = 0.0f, fractionalDelay = 0.0f;
};
