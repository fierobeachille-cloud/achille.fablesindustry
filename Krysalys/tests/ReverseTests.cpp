// Reverse (catalogue v9 §16, module 17) : chaque segment rejoue le précédent en miroir (impulsion à la bonne place),
// calé sur l'hôte ; passe tel quel avant le premier segment complet ; jointures sans clic ; silence après la queue.

#include "helpers/AudioTestHelpers.h"

#include <catch2/catch_test_macros.hpp>

using namespace TestAudio;

namespace
{
    struct FakePlayHead : juce::AudioPlayHead
    {
        double bpm = 120.0, ppq = 0.0;

        juce::Optional<PositionInfo> getPosition() const override
        {
            PositionInfo info;
            info.setBpm (bpm);
            info.setPpqPosition (ppq);
            info.setIsPlaying (true);
            info.setTimeSignature (juce::AudioPlayHead::TimeSignature { 4, 4 });
            return info;
        }
    };

    std::unique_ptr<ChrysalisProcessor> reverse (int mode)
    {
        auto p = makeProcessor();
        set (*p, "reverse_on", 1.0f);
        p->selectMode (p->getRack().indexOf ("reverse"), mode);
        return p;
    }

    // Sortie gauche pour une entrée donnée échantillon par échantillon (même valeur sur les deux canaux), hôte qui avance.
    std::vector<float> run (ChrysalisProcessor& p, FakePlayHead& host, int totalSamples, const std::function<float (int)>& input)
    {
        juce::AudioBuffer<float> buffer (2, defaultBlock);
        juce::MidiBuffer midi;
        std::vector<float> out;

        for (int start = 0; start < totalSamples; start += defaultBlock)
        {
            for (int i = 0; i < defaultBlock; ++i)
            {
                const auto v = input (start + i);
                buffer.setSample (0, i, v);
                buffer.setSample (1, i, v);
            }

            p.processBlock (buffer, midi);
            host.ppq += defaultBlock / defaultRate * host.bpm / 60.0;

            for (int i = 0; i < defaultBlock; ++i)
                out.push_back (buffer.getSample (0, i));
        }

        out.erase (out.begin(), out.begin() + (std::ptrdiff_t) p.getLatencySamples());
        return out;
    }
}

TEST_CASE ("Reverse : une impulsion revient en miroir dans le segment suivant", "[reverse]")
{
    FakePlayHead host;
    auto p = reverse (0);  // Classic : une noire (0,5 s à 120 BPM)
    set (*p, "reverse_fade", 1.0f);
    p->setPlayHead (&host);

    const int segment = (int) (0.5 * defaultRate);
    const int impulseAt = 2 * segment + 1000;
    const auto out = run (*p, host, 5 * segment, [=] (int n) { return n == impulseAt ? 1.0f : 0.0f; });

    // Segment 3 : l'impulsion (1000 échantillons après le début du segment 2) ressort à 1000 échantillons de la fin.
    const auto expected = (size_t) (4 * segment - 1001);
    size_t at = 0;
    float peak = 0.0f;

    for (size_t i = (size_t) (3 * segment); i < (size_t) (4 * segment); ++i)
        if (std::abs (out[i]) > peak)
        {
            peak = std::abs (out[i]);
            at = i;
        }

    INFO ("crête " << peak << " à " << at << " (attendue à " << expected << ")");
    CHECK (peak > 0.9f);
    CHECK ((int) at - (int) expected <= 2);
    CHECK ((int) expected - (int) at <= 2);
    p->setPlayHead (nullptr);
}

TEST_CASE ("Reverse : au démarrage, le son passe tel quel jusqu'au premier segment complet", "[reverse]")
{
    FakePlayHead host;
    host.ppq = 0.25;  // départ au milieu d'un segment
    auto p = reverse (0);
    p->setPlayHead (&host);
    const auto out = run (*p, host, (int) (0.4 * defaultRate), [] (int) { return 0.5f; });

    // Après la montée de l'effet (60 ms), avant la première jointure (0,25 s) : l'entrée telle quelle.
    float low = 1.0f, high = 0.0f;

    for (auto i = (size_t) (0.1 * defaultRate); i < (size_t) (0.24 * defaultRate); ++i)
    {
        low = juce::jmin (low, out[i]);
        high = juce::jmax (high, out[i]);
    }

    CHECK (low > 0.49f);
    CHECK (high < 0.51f);
    p->setPlayHead (nullptr);
}

TEST_CASE ("Reverse : jointures sans clic, tous modes ; silence après la queue", "[reverse][clicks]")
{
    for (int mode = 0; mode < 5; ++mode)
    {
        FakePlayHead host;
        auto p = reverse (mode);
        p->setPlayHead (&host);
        Source sine;
        Stats reference, s;
        auto plain = makeProcessor();
        process (*plain, &sine, blocksFor (3.0), reference);

        Source sine2;
        process (*p, &sine2, blocksFor (3.0), s, defaultBlock, [&] (int) { host.ppq += defaultBlock / defaultRate * 2.0; });
        INFO ("mode " << mode << " : courbure " << s.maxCurvature << " (sans effet " << reference.maxCurvature << ")");
        CHECK (s.finite);
        CHECK (s.maxCurvature < reference.maxCurvature * 2.0f);

        Stats tail, end;
        process (*p, nullptr, blocksFor (p->getTailLengthSeconds()), tail, defaultBlock, [&] (int) { host.ppq += defaultBlock / defaultRate * 2.0; });
        process (*p, nullptr, blocksFor (0.3), end, defaultBlock, [&] (int) { host.ppq += defaultBlock / defaultRate * 2.0; });
        CHECK (end.peak < 1.0e-4f);
        p->setPlayHead (nullptr);
    }
}

TEST_CASE ("Reverse v0.11 : changer Length en cours de jeu ne claque pas", "[reverse][clicks]")
{
    for (int from = 0; from < 4; ++from)
        for (int to = 0; to < 4; ++to)
        {
            if (from == to)
                continue;

            bool finite = true;
            const auto ratio = transitionRatio ([from] (ChrysalisProcessor& q) { set (q, "reverse_on", 1.0f); set (q, "reverse_division", (float) from); },
                                                [to] (ChrysalisProcessor& q) { set (q, "reverse_division", (float) to); }, finite);
            INFO ("Length " << from << " -> " << to << " : x" << ratio);
            CHECK (finite);
            CHECK (ratio < clickThreshold);
        }
}
