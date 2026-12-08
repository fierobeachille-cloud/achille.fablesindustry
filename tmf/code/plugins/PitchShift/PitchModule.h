#pragma once

// Pitch Shift The Mix : le module PitchShift de Chrysalis (têtes tournantes), plus un second moteur (amélioration v1,
// technologies.html) : « Spectral », la transposition par analyse spectrale de Signalsmith Stretch (MIT), qui ne graine
// plus sur les grands écarts et peut garder les formants (une voix transposée garde son timbre).
//  - Engine = Tape (défaut) : traitement exactement celui de Chrysalis, latence 0 (vérifié par les tests).
//  - Engine = Spectral : latence déclarée (~120 ms à 48 kHz), compensée par l'hôte. Le moteur actif est choisi à la
//    préparation ; changer Engine relance la préparation depuis le thread de l'interface (PitchProcessor).
// Spread garde son sens (gauche plus bas, droite plus haut) : un transpositeur par canal.
#include "dsp/modules/PitchShift.h"
#include "dsp/core/Svf.h"

#include "third_party/signalsmith-stretch/signalsmith-stretch.h"

#include <array>
#include <vector>

class PitchModule : public PitchShift
{
public:
    enum Engine { tape = 0, spectral = 1 };

    PitchModule()
    {
        declareGroup ("Engine", { "engine", "formants" });
    }

    // Moteur utilisé par le traitement (fixé à la préparation).
    int getPreparedEngine() const noexcept { return preparedEngine; }
    int getRequestedEngine() const noexcept { return engineParam != nullptr ? juce::roundToInt (engineParam->load()) : tape; }

protected:
    void addModuleParameters (juce::AudioProcessorParameterGroup& group) override
    {
        PitchShift::addModuleParameters (group);
        addChoice (group, "engine", "Engine", { "Tape", "Spectral" }, tape);
        addChoice (group, "formants", "Formants", { "Keep", "Follow" }, 0);
    }

    void attachModule (juce::AudioProcessorValueTreeState& apvts) override
    {
        PitchShift::attachModule (apvts);
        auto raw = [&] (const char* suffix) { return apvts.getRawParameterValue (paramId (suffix)); };
        engineParam = raw ("engine");
        formantsParam = raw ("formants");
        semitonesParam = raw ("semitones");
        fineParam = raw ("fine");
        spreadParam = raw ("spread");
        toneParam = raw ("tone");
    }

    void prepareModule (const juce::dsp::ProcessSpec& spec) override
    {
        PitchShift::prepareModule (spec);
        sampleRate = spec.sampleRate;
        preparedEngine = getRequestedEngine();
        channels = juce::jlimit (1, 2, (int) spec.numChannels);
        latency = 0;

        if (preparedEngine == spectral)
        {
            for (int c = 0; c < channels; ++c)
            {
                stretch[(size_t) c].presetDefault (1, (float) sampleRate);
                stretch[(size_t) c].reset();
            }

            latency = stretch[0].inputLatency() + stretch[0].outputLatency();
            scratch.assign ((size_t) spec.maximumBlockSize, 0.0f);
            toneHz.reset (sampleRate, 0.05);
        }
    }

    int getModuleLatency() const noexcept override { return latency; }

    void resetModule() noexcept override
    {
        PitchShift::resetModule();

        if (preparedEngine == spectral)
        {
            for (int c = 0; c < channels; ++c)
                stretch[(size_t) c].reset();

            toneHz.setCurrentAndTargetValue (toneParam->load());
            toneCoeffs = Svf::coeffs (toneHz.getCurrentValue(), sampleRate);

            for (auto& f : tone)
                f.reset();
        }
    }

    void processWet (juce::dsp::AudioBlock<float> block) noexcept override
    {
        if (preparedEngine != spectral)
        {
            PitchShift::processWet (block);
            return;
        }

        const auto numChannels = juce::jmin ((int) block.getNumChannels(), channels);
        const auto numSamples = (int) block.getNumSamples();

        if ((int) scratch.size() < numSamples)
            return;  // bloc plus grand qu'annoncé : on laisse passer (ne devrait pas arriver)

        const auto semitones = std::round (semitonesParam->load()) + fineParam->load() * 0.01f;
        const auto halfSpread = 0.5f * juce::jlimit (0.0f, 25.0f, spreadParam->load() * 2.0f * getMacro()) * 0.01f;
        const bool keepFormants = formantsParam->load() < 0.5f;
        toneHz.setTargetValue (toneParam->load());
        const auto filtered = toneParam->load() < 19900.0f;

        for (int c = 0; c < numChannels; ++c)
        {
            auto& s = stretch[(size_t) c];
            const auto channelSemis = semitones + (numChannels == 2 ? (c == 0 ? -halfSpread : halfSpread) : 0.0f);
            s.setTransposeSemitones (channelSemis);
            s.setFormantFactor (1.0f, keepFormants);

            auto* data = block.getChannelPointer ((size_t) c);
            std::copy (data, data + numSamples, scratch.begin());
            float* in[1] = { scratch.data() };
            float* out[1] = { data };
            s.process (in, numSamples, out, numSamples);
        }

        if (filtered)
            for (int i = 0; i < numSamples; ++i)
            {
                if (toneHz.isSmoothing() && i % 32 == 0)
                    toneCoeffs = Svf::coeffs (toneHz.skip (juce::jmin (32, numSamples - i)), sampleRate);

                for (int c = 0; c < numChannels; ++c)
                {
                    auto& sample = block.getChannelPointer ((size_t) c)[i];
                    sample = tone[(size_t) c].lowPass (sample, toneCoeffs);
                }
            }
    }

private:
    std::atomic<float>* engineParam = nullptr;
    std::atomic<float>* formantsParam = nullptr;
    std::atomic<float>* semitonesParam = nullptr;
    std::atomic<float>* fineParam = nullptr;
    std::atomic<float>* spreadParam = nullptr;
    std::atomic<float>* toneParam = nullptr;

    double sampleRate = 44100.0;
    int preparedEngine = tape, channels = 2, latency = 0;
    std::array<signalsmith::stretch::SignalsmithStretch<float>, 2> stretch;
    std::vector<float> scratch;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> toneHz { 16000.0f };
    Svf::Coeffs toneCoeffs;
    std::array<Svf, 2> tone;
};
