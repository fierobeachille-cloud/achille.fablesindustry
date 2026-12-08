#include "AutoInput.h"

#include <algorithm>
#include <cmath>

void AutoInput::prepare (double newSampleRate) noexcept
{
    sampleRate = newSampleRate;
    blockLength = juce::jmax (1, juce::roundToInt (0.01 * sampleRate));

    // Un changement de configuration pendant l'écoute l'interrompt proprement (rien n'est appliqué).
    if (state.load() == State::listening)
        finish (State::failed, Failure::unreliable);
}

void AutoInput::acknowledge() noexcept
{
    auto expected = State::success;

    if (! state.compare_exchange_strong (expected, State::idle))
    {
        expected = State::failed;
        state.compare_exchange_strong (expected, State::idle);
    }
}

void AutoInput::expire() noexcept
{
    auto expected = State::listening;

    if (state.compare_exchange_strong (expected, State::failed))
    {
        failure.store (Failure::noAudio);
        progress.store (0.0f);
    }
}

void AutoInput::begin() noexcept
{
    blockFill = 0;
    blockSquares = 0.0;
    blockPeak = 0.0f;
    blockClips = 0;
    samplesSeen = 0;
    firstBlock = true;
    floorDb = 0.0f;
    run = pendingCount = 0;
    activeCount = 0;
    activeClips = 0;
    estimateCount = blocksSinceEvaluation = 0;
    failure.store (Failure::none);
    progress.store (0.0f);
    state.store (State::listening);
}

void AutoInput::finish (State result, Failure why, float gain) noexcept
{
    failure.store (why);

    if (result == State::success)
    {
        resultDb.store (gain);
        resultCount.fetch_add (1);
    }

    progress.store (0.0f);
    state.store (result);
}

void AutoInput::process (const float* const* channels, int numChannels, int numSamples, bool transportKnown, bool playing,
                         bool bypassed) noexcept
{
    if (startRequested.exchange (false))
    {
        // Bypass engagé : analyse indisponible.
        if (bypassed)
        {
            finish (State::failed, Failure::bypassed);
            return;
        }

        cancelRequested.store (false);  // une annulation d'un cycle précédent ne vise pas celui-ci
        begin();
        wasPlaying = transportKnown && playing;
    }

    if (state.load() != State::listening)
        return;

    // Annulation par l'utilisateur : retour au repos, sans message d'échec ni changement d'INPUT.
    if (cancelRequested.exchange (false))
    {
        progress.store (0.0f);
        state.store (State::idle);
        return;
    }

    if (bypassed)
    {
        finish (State::failed, Failure::bypassed);
        return;
    }

    // Lecture -> arrêt pendant l'analyse : abandon, rien n'est appliqué. Sans information de transport : on continue.
    if (transportKnown)
    {
        if (wasPlaying && ! playing)
        {
            finish (State::failed, Failure::transportStopped);
            return;
        }

        wasPlaying = playing;
    }

    for (int i = 0; i < numSamples; ++i)
    {
        float peak = 0.0f;
        float square = 0.0f;

        for (int c = 0; c < numChannels; ++c)
        {
            const auto x = channels[c][i];
            peak = juce::jmax (peak, std::abs (x));
            square += x * x;
        }

        blockSquares += square / (float) juce::jmax (1, numChannels);
        blockPeak = juce::jmax (blockPeak, peak);
        blockClips += peak >= 0.999f ? 1 : 0;

        if (++blockFill >= blockLength)
        {
            endBlock();

            if (state.load() != State::listening)
                return;
        }
    }
}

void AutoInput::endBlock() noexcept
{
    const auto rmsDb = (float) (10.0 * std::log10 (blockSquares / blockLength + 1.0e-30));
    const auto peakDb = 20.0f * std::log10 (juce::jmax (blockPeak, 1.0e-12f));
    const auto clips = blockClips;
    samplesSeen += blockFill;
    blockFill = 0;
    blockSquares = 0.0;
    blockPeak = 0.0f;
    blockClips = 0;

    // Plancher de bruit : descend aussitôt, remonte de 5 dB/s.
    if (firstBlock)
        floorDb = rmsDb, firstBlock = false;
    else if (rmsDb < floorDb)
        floorDb = rmsDb;
    else
        floorDb = juce::jmin (rmsDb, floorDb + 0.05f);

    const auto candidate = rmsDb >= floorDb + 12.0f && rmsDb > -80.0f;

    // Suite d'au moins 80 ms (8 blocs) : les blocs attendent dans « pending » puis sont comptés ensemble.
    auto commit = [this] (float r, float p, int c)
    {
        if (activeCount < maxBlocks)
        {
            activeRms[(size_t) activeCount] = r;
            activePeak[(size_t) activeCount] = p;
            ++activeCount;
            activeClips += c;
        }
    };

    if (candidate)
    {
        ++run;

        if (run <= 8)
        {
            pendingRms[(size_t) (run - 1)] = rmsDb;
            pendingPeak[(size_t) (run - 1)] = peakDb;
            pendingClips[(size_t) (run - 1)] = clips;
            pendingCount = run;

            if (run == 8)
            {
                for (int k = 0; k < pendingCount; ++k)
                    commit (pendingRms[(size_t) k], pendingPeak[(size_t) k], pendingClips[(size_t) k]);

                pendingCount = 0;
            }
        }
        else
        {
            commit (rmsDb, peakDb, clips);
        }
    }
    else
    {
        run = 0;
        pendingCount = 0;
    }

    const auto activeSeconds = activeCount * 0.01;
    progress.store ((float) juce::jmin (1.0, juce::jmax (activeSeconds / reliableSeconds, samplesSeen / (maxSeconds * sampleRate)) * 0.999));

    if (++blocksSinceEvaluation >= 10)  // toutes les 100 ms
    {
        blocksSinceEvaluation = 0;
        evaluate();
    }

    if (state.load() == State::listening && samplesSeen >= (juce::int64) (maxSeconds * sampleRate))
    {
        // 10 s : pas d'estimation fiable. Signal quasi muet ou saturé : l'échec le dit.
        if (activeCount == 0 || activeLevel() < -60.0f)
            finish (State::failed, Failure::tooQuiet);
        else
            finish (State::failed, Failure::unreliable);
    }
}

float AutoInput::median (const std::array<float, maxBlocks>& values, int count, float fraction) noexcept
{
    std::copy (values.begin(), values.begin() + count, scratch.begin());
    const auto k = juce::jlimit (0, count - 1, (int) std::floor (fraction * (float) (count - 1) + 0.5f));
    std::nth_element (scratch.begin(), scratch.begin() + k, scratch.begin() + count);
    return scratch[(size_t) k];
}

float AutoInput::activeLevel() noexcept
{
    const auto ceiling = median (activeRms, activeCount, 0.99f);
    double power = 0.0;
    int count = 0;

    for (int k = 0; k < activeCount; ++k)
        if (activeRms[(size_t) k] <= ceiling)
            power += std::pow (10.0, activeRms[(size_t) k] / 10.0), ++count;

    return (float) (10.0 * std::log10 (power / juce::jmax (1, count) + 1.0e-30));
}

void AutoInput::evaluate() noexcept
{
    if (activeCount == 0)
        return;

    const auto estimate = activeLevel();

    // Historique des estimations sur la dernière seconde (10 x 100 ms).
    for (size_t k = estimates.size() - 1; k > 0; --k)
        estimates[k] = estimates[k - 1];

    estimates[0] = estimate;
    estimateCount = juce::jmin ((int) estimates.size(), estimateCount + 1);

    if (activeCount * 0.01 < reliableSeconds || estimateCount < (int) estimates.size())
        return;

    const auto [low, high] = std::minmax_element (estimates.begin(), estimates.end());

    if (*high - *low > 2.0f)  // pas encore stable à ± 1 dB
        return;

    // Fiable : décision.
    if (estimate < -60.0f)
        return finish (State::failed, Failure::tooQuiet);

    if ((double) activeClips > 0.001 * (double) activeCount * blockLength)
        return finish (State::failed, Failure::saturated);

    const auto peak999 = median (activePeak, activeCount, 0.999f);
    auto gain = juce::jmin (referenceDb - estimate, peakCeilingDb - peak999);
    gain = std::round (gain * 10.0f) / 10.0f;

    if (std::abs (gain) > maxGainDb)
        return finish (State::failed, Failure::outOfRange);

    finish (State::success, Failure::none, gain);
}
