#pragma once

// Stereo Width The Mix : le module StereoWidth de Chrysalis, plus une option « Level » (amélioration v1,
// technologies.html) : élargir monte le niveau perçu (le side grossit) ; avec Level sur Match, un gain lent ramène la
// puissance de sortie à celle de l'entrée, pour comparer les largeurs à l'oreille sans être trompé par le volume.
// Level sur Off (défaut) : le traitement est exactement celui de Chrysalis (vérifié par les tests).
#include "dsp/modules/StereoWidth.h"

class WidthModule : public StereoWidth
{
public:
    WidthModule()
    {
        declareGroup ("Level", { "level" });
    }

protected:
    void addModuleParameters (juce::AudioProcessorParameterGroup& group) override
    {
        StereoWidth::addModuleParameters (group);
        addChoice (group, "level", "Level", { "Off", "Match" }, 0);
    }

    void attachModule (juce::AudioProcessorValueTreeState& apvts) override
    {
        StereoWidth::attachModule (apvts);
        levelParam = apvts.getRawParameterValue (paramId ("level"));
    }

    void prepareModule (const juce::dsp::ProcessSpec& spec) override
    {
        StereoWidth::prepareModule (spec);
        // Mesure de puissance sur ~400 ms, gain lissé sur 200 ms : suit la largeur, pas la dynamique du morceau.
        powerCoeff = (float) std::exp (-1.0 / (0.4 * spec.sampleRate));
        gain.reset (spec.sampleRate, 0.2);
    }

    void resetModule() noexcept override
    {
        StereoWidth::resetModule();
        inPower = outPower = 0.0f;
        gain.setCurrentAndTargetValue (1.0f);
    }

    void processWet (juce::dsp::AudioBlock<float> block) noexcept override
    {
        const bool match = levelParam != nullptr && levelParam->load() >= 0.5f && block.getNumChannels() >= 2;

        if (! match && ! gain.isSmoothing() && gain.getCurrentValue() == 1.0f)
        {
            StereoWidth::processWet (block);
            return;
        }

        const auto numSamples = (int) block.getNumSamples();
        auto* left = block.getChannelPointer (0);
        auto* right = block.getChannelPointer (1);

        // Puissance d'entrée de ce bloc (avant traitement).
        float blockIn = 0.0f;
        for (int i = 0; i < numSamples; ++i)
            blockIn += left[i] * left[i] + right[i] * right[i];

        StereoWidth::processWet (block);

        float blockOut = 0.0f;
        for (int i = 0; i < numSamples; ++i)
            blockOut += left[i] * left[i] + right[i] * right[i];

        const auto k = std::pow (powerCoeff, (float) numSamples);
        inPower = k * inPower + (1.0f - k) * blockIn / (float) juce::jmax (1, numSamples);
        outPower = k * outPower + (1.0f - k) * blockOut / (float) juce::jmax (1, numSamples);

        // Silence : on garde le gain actuel. Correction bornée à ±6 dB.
        if (match && outPower > 1.0e-9f && inPower > 1.0e-9f)
            gain.setTargetValue (juce::jlimit (0.5f, 2.0f, std::sqrt (inPower / outPower)));
        else if (! match)
            gain.setTargetValue (1.0f);

        for (int i = 0; i < numSamples; ++i)
        {
            const auto g = gain.getNextValue();
            left[i] *= g;
            right[i] *= g;
        }
    }

private:
    std::atomic<float>* levelParam = nullptr;
    float powerCoeff = 0.9999f, inPower = 0.0f, outPower = 0.0f;
    juce::SmoothedValue<float> gain { 1.0f };
};
