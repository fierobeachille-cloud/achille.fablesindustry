#pragma once

// Processeur de Pitch Shift : le socle commun, plus le changement de moteur. Le moteur Spectral a une latence, fixée à la
// préparation ; quand Engine change, on relance la préparation depuis le thread de l'interface (traitement suspendu le
// temps de l'opération), et la nouvelle latence est annoncée à l'hôte.
#include "PitchModule.h"
#include "single/SingleProcessor.h"

class PitchProcessor : public SingleProcessor, private juce::Timer
{
public:
    explicit PitchProcessor (SingleSpec spec) : SingleProcessor (std::move (spec))
    {
        startTimerHz (10);
    }

    ~PitchProcessor() override { stopTimer(); }

    void prepareToPlay (double sampleRate, int samplesPerBlock) override
    {
        SingleProcessor::prepareToPlay (sampleRate, samplesPerBlock);
        preparedRate = sampleRate;
        preparedBlock = samplesPerBlock;
    }

    // Applique tout de suite un changement de moteur en attente (thread de l'interface ; utilisé aussi par les tests).
    void applyEngineChange()
    {
        auto* module = dynamic_cast<PitchModule*> (&getModule());

        if (module == nullptr || preparedBlock <= 0 || module->getRequestedEngine() == module->getPreparedEngine())
            return;

        suspendProcessing (true);
        prepareToPlay (preparedRate, preparedBlock);
        suspendProcessing (false);
    }

private:
    void timerCallback() override { applyEngineChange(); }

    double preparedRate = 0.0;
    int preparedBlock = 0;
};
