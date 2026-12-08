#include "Engine.h"

void CalyxEngine::prepare (double newSampleRate) noexcept
{
    sampleRate = newSampleRate;
    chain.prepare (sampleRate);
    brightness.prepare (sampleRate);

    inputGain.reset (sampleRate, 0.05);
    outputGain.reset (sampleRate, 0.1);  // AUTO GAIN et OUTPUT : transitions de 100 ms (brief : 50 à 150 ms)
    compress.reset (sampleRate, 0.1);
    engage.reset (sampleRate, 0.02);
    bypassMix.reset (sampleRate, 0.003);
    gainHistory.prepare (sampleRate);
    reset();
}

void CalyxEngine::reset() noexcept
{
    // Les lissages repartent de leur cible (pas de glissement au chargement d'un projet).
    engage.setTargetValue (compress.getTargetValue() > 0.0f ? 1.0f : 0.0f);

    for (auto* s : { &inputGain, &compress, &engage, &bypassMix })
        s->setCurrentAndTargetValue (s->getTargetValue());

    chain.reset();
    brightness.reset();
    settingsCompress = settingsRelease = -1.0f;
    controlCountdown = 0;

    autoGainMeter.setCompress (compress.getTargetValue());
    autoGainTarget.store (computeAutoGainDb(), std::memory_order_relaxed);
    updateOutputTarget();
    outputGain.setCurrentAndTargetValue (outputGain.getTargetValue());
}

void CalyxEngine::setCompress (float percent) noexcept
{
    const auto value = juce::jlimit (0.0f, 1.0f, percent * 0.01f);
    compress.setTargetValue (value);

    // Au-dessus de 0 % : chaîne complète, tout de suite. Retour à 0 % : la chaîne attend la fin du glissement de
    // COMPRESS (voir processTreated) avant de se retirer.
    if (value > 0.0f && engage.getTargetValue() <= 0.0f)
    {
        // La chaîne repart de zéro quand on quitte 0 % (pas d'enveloppe restée d'une ancienne écoute).
        if (engage.getCurrentValue() <= 0.0f)
            chain.reset();

        engage.setTargetValue (1.0f);
    }
}

void CalyxEngine::setBrightness (float percent) noexcept
{
    const auto value = juce::jlimit (0.0f, 1.0f, percent * 0.01f);

    if (value != brightness.getTarget())
    {
        brightness.setAmount (value);
        autoGainMeter.setBrightness (value);
    }
}

void CalyxEngine::setOutputDb (float db) noexcept
{
    if (db != outputDb)
    {
        outputDb = db;
        updateOutputTarget();
    }
}

void CalyxEngine::setAutoGainEnabled (bool enabled) noexcept
{
    if (enabled != autoGainEnabled)
    {
        autoGainEnabled = enabled;
        updateOutputTarget();
    }
}

void CalyxEngine::updateOutputTarget() noexcept
{
    outputGain.setTargetValue (Dynamics::dbToGain (outputDb + (autoGainEnabled ? autoGainTarget.load (std::memory_order_relaxed) : 0.0f)));
}

float CalyxEngine::computeAutoGainDb() const noexcept
{
    // Rien d'engagé : 0 dB exactement (la sortie est l'entrée). BRIGHTNESS seul : sa part seulement.
    if (! isChainEngaged())
        return brightness.isActive() ? autoGainMeter.getBrightnessDb() : 0.0f;

    return autoGainMeter.getGainDb();
}

void CalyxEngine::refreshAutoGain() noexcept
{
    const auto db = computeAutoGainDb();

    if (db != autoGainTarget.load (std::memory_order_relaxed))
    {
        autoGainTarget.store (db, std::memory_order_relaxed);
        updateOutputTarget();
    }
}

void CalyxEngine::process (float* const* channels, int numChannels, int numSamples) noexcept
{
    numChannels = juce::jlimit (0, 2, numChannels);

    if (numChannels == 0)
        return;

    for (int start = 0; start < numSamples; start += chunk)
    {
        const auto length = juce::jmin (chunk, numSamples - start);
        float* part[2] { channels[0] + start, numChannels > 1 ? channels[1] + start : nullptr };
        processChunk (part, numChannels, length);
    }
}

void CalyxEngine::processChunk (float* const* channels, int numChannels, int numSamples) noexcept
{
    // Entrée brute : chemin contourné (0 %) et chemin du bypass.
    for (int c = 0; c < numChannels; ++c)
        std::copy (channels[c], channels[c] + numSamples, dry[(size_t) c].begin());

    processTreated (channels, numChannels, numSamples);

    // BYPASS : fondu linéaire (gain constant : les deux signaux sont corrélés) ; engagé et immobile = entrée brute exacte.
    if (bypassMix.isSmoothing())
    {
        for (int i = 0; i < numSamples; ++i)
        {
            const auto m = bypassMix.getNextValue();

            for (int c = 0; c < numChannels; ++c)
                channels[c][i] += m * (dry[(size_t) c][(size_t) i] - channels[c][i]);
        }
    }
    else if (bypassMix.getTargetValue() > 0.5f)
    {
        for (int c = 0; c < numChannels; ++c)
            std::copy (dry[(size_t) c].begin(), dry[(size_t) c].begin() + numSamples, channels[c]);
    }

    gainHistory.write (getDisplayReduction(), channels, numChannels, numSamples);
}

void CalyxEngine::applyInput (float* const* channels, int numChannels, int numSamples) noexcept
{
    // INPUT : vrai gain d'entrée (brief V3 § 2), sans aucune compensation plus loin. 0 dB immobile : audio intact.
    if (inputGain.isSmoothing())
    {
        for (int i = 0; i < numSamples; ++i)
        {
            const auto g = inputGain.getNextValue();

            for (int c = 0; c < numChannels; ++c)
                channels[c][i] *= g;
        }
    }
    else if (const auto g = inputGain.getTargetValue(); g != 1.0f)
    {
        for (int c = 0; c < numChannels; ++c)
            juce::FloatVectorOperations::multiply (channels[c], g, numSamples);
    }
}

void CalyxEngine::processTreated (float* const* channels, int numChannels, int numSamples) noexcept
{
    const auto chainOn = isChainEngaged();
    applyInput (channels, numChannels, numSamples);

    // Chaîne et BRIGHTNESS contournés : sortie = entrée x INPUT x gain de sortie. AUTO GAIN vaut alors 0 dB : à INPUT et
    // OUTPUT = 0 dB, l'audio n'est pas touché (nul exact).
    if (! chainOn && ! brightness.isActive())
    {
        compress.skip (numSamples);
        displayReduction.store (0.0f, std::memory_order_relaxed);
        refreshAutoGain();

        if (outputGain.isSmoothing() || outputGain.getTargetValue() != 1.0f)
            for (int i = 0; i < numSamples; ++i)
            {
                const auto g = outputGain.getNextValue();

                for (int c = 0; c < numChannels; ++c)
                    channels[c][i] *= g;
            }

        return;
    }

    if (chainOn)
    {
        for (int c = 0; c < numChannels; ++c)
            std::copy (channels[c], channels[c] + numSamples, wet[(size_t) c].begin());

        // Chaîne, réglages recalculés tous les 32 échantillons depuis COMPRESS lissé et RELEASE (seulement s'ils ont
        // bougé). La grille continue d'un bloc à l'autre : même résultat quelle que soit la taille des blocs de l'hôte.
        for (int start = 0; start < numSamples;)
        {
            if (controlCountdown <= 0)
            {
                controlCountdown = controlInterval;
                const auto value = compress.isSmoothing() ? compress.skip (controlInterval) : compress.getTargetValue();

                if (value != settingsCompress || release != settingsRelease)
                {
                    // Pendant le fondu de sortie de 0 %, la chaîne garde les réglages de la plus petite valeur engagée.
                    chain.setSettings (MacroCurves::settingsFor (juce::jmax (value, 0.001f), release));
                    autoGainMeter.setCompress (value);
                    settingsCompress = value;
                    settingsRelease = release;
                }

                // Retour à 0 % : COMPRESS a fini de glisser, la chaîne se retire (fondu de 20 ms).
                if (compress.getTargetValue() <= 0.0f && ! compress.isSmoothing() && engage.getTargetValue() > 0.0f)
                    engage.setTargetValue (0.0f);
            }

            const auto length = juce::jmin (controlCountdown, numSamples - start);
            float* part[2] { wet[0].data() + start, wet[1].data() + start };
            chain.process (part, numChannels, length);
            controlCountdown -= length;
            start += length;
        }

        // Fondu avec le chemin contourné (entrée x INPUT).
        for (int i = 0; i < numSamples; ++i)
        {
            const auto e = engage.getNextValue();

            for (int c = 0; c < numChannels; ++c)
                channels[c][i] = e * wet[(size_t) c][(size_t) i] + (1.0f - e) * channels[c][i];
        }
    }
    else
    {
        compress.skip (numSamples);
    }

    // BRIGHTNESS, après les compressions et avant le gain de sortie.
    brightness.process (channels, numChannels, numSamples);

    // Gain de sortie : AUTO GAIN (d'après les réglages, suit COMPRESS lissé) + OUTPUT, lissé sur 100 ms.
    refreshAutoGain();

    for (int i = 0; i < numSamples; ++i)
    {
        const auto g = outputGain.getNextValue();

        for (int c = 0; c < numChannels; ++c)
            channels[c][i] *= g;
    }

    displayReduction.store (chainOn ? engage.getCurrentValue() * chain.getAverageReduction() : 0.0f, std::memory_order_relaxed);

    // Fin du fondu vers 0 % : la chaîne est laissée de côté (elle repartira de zéro).
    if (chainOn && ! isChainEngaged())
        settingsCompress = -1.0f;
}
