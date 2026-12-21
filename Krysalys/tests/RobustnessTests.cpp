#include "helpers/AudioTestHelpers.h"

#include <catch2/catch_test_macros.hpp>

using namespace TestAudio;

namespace
{
    // Niveau d'un preset à un sample rate et une taille de bloc donnés (0,5 s de mise en route, 1 s mesurée).
    Stats presetAt (const juce::String& preset, double rate, int blockSize, int preparedBlockSize)
    {
        auto p = makeProcessor (rate, preparedBlockSize);
        loadPreset (*p, preset);

        Source saw;
        saw.saw = true;
        saw.sampleRate = rate;
        Stats warm, s;
        const auto blocks = [&] (double seconds) { return juce::jmax (1, (int) (seconds * rate / blockSize)); };
        process (*p, &saw, blocks (0.5), warm, blockSize);
        process (*p, &saw, blocks (1.0), s, blockSize);
        return s;
    }
}

TEST_CASE ("Tous les sample rates et toutes les tailles de bloc", "[robustness]")
{
    for (auto preset : { "Dark Orchidae", "Midnight Bloom", "Neon Dahlia" })
    {
        const auto reference = presetAt (preset, 48000.0, 512, 512).gainDb();

        for (auto rate : { 44100.0, 48000.0, 88200.0, 96000.0, 192000.0 })
        {
            for (auto blockSize : { 1, 16, 512, 2048 })
            {
                const auto s = presetAt (preset, rate, blockSize, juce::jmax (blockSize, 512));
                INFO (preset << " à " << rate << " Hz, blocs de " << blockSize << " : " << s.gainDb() << " dB (référence "
                             << reference << " dB), crête " << s.peak);
                CHECK (s.finite);
                CHECK (s.peak < 2.0f);
                CHECK (std::abs (s.gainDb() - reference) < 6.0);
            }
        }
    }
}

TEST_CASE ("Un buffer avec moins de canaux que prévu ne fait pas planter", "[robustness]")
{
    // Un hôte correct ne le fait jamais, mais le plugin ne doit pas lire hors du buffer s'il le fait.
    auto p = makeProcessor();
    loadPreset (*p, "Midnight Bloom");
    juce::AudioBuffer<float> buffer (1, 512);
    juce::MidiBuffer midi;
    Source saw;
    saw.saw = true;

    for (int b = 0; b < 20; ++b)
    {
        saw.fill (buffer, 512);
        p->processBlock (buffer, midi);
    }

    CHECK (std::isfinite (buffer.getMagnitude (0, 0, 512)));
}

TEST_CASE ("Blocs vides et blocs plus grands que prévu", "[robustness]")
{
    auto p = makeProcessor (48000.0, 256);
    loadPreset (*p, "Midnight Bloom");
    juce::MidiBuffer midi;

    SECTION ("bloc de 0 échantillon")
    {
        juce::AudioBuffer<float> empty (2, 0);
        p->processBlock (empty, midi);
        SUCCEED();
    }

    SECTION ("bloc 4 fois plus grand que celui annoncé à prepareToPlay")
    {
        Source saw;
        saw.saw = true;
        Stats s;
        process (*p, &saw, 50, s, 1024);
        CHECK (s.finite);
        CHECK (s.peak < 2.0f);
    }
}

TEST_CASE ("Changer de sample rate en cours de route", "[robustness]")
{
    auto p = makeProcessor (44100.0, 512);
    loadPreset (*p, "Dark Orchidae");
    Source saw;
    saw.saw = true;
    Stats first;
    process (*p, &saw, 40, first);

    p->releaseResources();
    p->setRateAndBufferSizeDetails (96000.0, 128);
    p->prepareToPlay (96000.0, 128);
    saw.sampleRate = 96000.0;

    Stats second;
    process (*p, &saw, 400, second, 128);
    CHECK (first.finite);
    CHECK (second.finite);
    CHECK (second.peak < 2.0f);
}

TEST_CASE ("Sortie mono", "[robustness]")
{
    ChrysalisProcessor p;
    auto layout = p.getBusesLayout();
    layout.getChannelSet (true, 0) = juce::AudioChannelSet::mono();
    layout.getChannelSet (false, 0) = juce::AudioChannelSet::mono();
    REQUIRE (p.setBusesLayout (layout));
    REQUIRE (p.getTotalNumOutputChannels() == 1);

    p.setRateAndBufferSizeDetails (48000.0, 512);
    p.prepareToPlay (48000.0, 512);
    loadPreset (p, "Midnight Bloom");

    juce::AudioBuffer<float> buffer (1, 512);
    juce::MidiBuffer midi;
    Source saw;
    saw.saw = true;
    float peak = 0.0f;

    for (int b = 0; b < 100; ++b)
    {
        saw.fill (buffer, 512);
        p.processBlock (buffer, midi);
        peak = juce::jmax (peak, buffer.getMagnitude (0, 0, 512));
    }

    CHECK (std::isfinite (peak));
    CHECK (peak < 2.0f);
}
