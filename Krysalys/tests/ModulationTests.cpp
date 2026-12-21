// Modulation (catalogue v9 §16, module 4) : Tremolo, Vibrato, Auto Pan ; formes d'onde, calage sur le tempo, sommation
// mono de l'Auto Pan intacte, pas de clic (Square compris).

#include "helpers/AudioTestHelpers.h"
#include "dsp/modules/Modulation.h"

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

    std::unique_ptr<ChrysalisProcessor> modulation (int mode)
    {
        auto p = makeProcessor();
        set (*p, "modulation_on", 1.0f);
        p->selectMode (p->getRack().indexOf ("modulation"), mode);
        return p;
    }

    // Sortie gauche / droite pour une entrée (gauche, droite) constante ; latence du plugin retirée.
    std::pair<std::vector<float>, std::vector<float>> render (ChrysalisProcessor& p, float left, float right, double seconds,
                                                              FakePlayHead* host = nullptr)
    {
        juce::AudioBuffer<float> buffer (2, defaultBlock);
        juce::MidiBuffer midi;
        std::vector<float> l, r;

        for (int b = 0; b < blocksFor (seconds); ++b)
        {
            for (int i = 0; i < defaultBlock; ++i)
            {
                buffer.setSample (0, i, left);
                buffer.setSample (1, i, right);
            }

            p.processBlock (buffer, midi);

            if (host != nullptr)
                host->ppq += defaultBlock / defaultRate * host->bpm / 60.0;

            for (int i = 0; i < defaultBlock; ++i)
            {
                l.push_back (buffer.getSample (0, i));
                r.push_back (buffer.getSample (1, i));
            }
        }

        const auto latency = (std::ptrdiff_t) p.getLatencySamples();
        l.erase (l.begin(), l.begin() + latency);
        r.erase (r.begin(), r.begin() + latency);
        return { l, r };
    }

    std::pair<float, float> range (const std::vector<float>& s, double from, double to)
    {
        auto low = 10.0f, high = -10.0f;

        for (auto i = (size_t) (from * defaultRate); i < juce::jmin (s.size(), (size_t) (to * defaultRate)); ++i)
        {
            low = juce::jmin (low, s[i]);
            high = juce::jmax (high, s[i]);
        }

        return { low, high };
    }
}

TEST_CASE ("Modulation : formes d'onde (0..1, période 1)", "[modulation]")
{
    using M = Modulation;

    for (const auto shape : { 0, 1, 2, 3 })
        for (float p = 0.0f; p < 1.0f; p += 0.05f)
        {
            const auto v = M::wave (shape, p, 0.0f, 1.0f);
            CHECK (v >= 0.0f);
            CHECK (v <= 1.0f);
            CHECK (std::abs (v - M::wave (shape, p + 1.0f, 0.0f, 1.0f)) < 1.0e-4f);
        }

    CHECK (M::wave (M::triangle, 0.5f, 0, 0) == 1.0f);
    CHECK (M::wave (M::square, 0.25f, 0, 0) == 1.0f);
    CHECK (M::wave (M::square, 0.75f, 0, 0) == 0.0f);
    CHECK (std::abs (M::wave (M::random, 0.0f, 0.2f, 0.9f) - 0.2f) < 1.0e-5f);
    CHECK (std::abs (M::wave (M::random, 0.999f, 0.2f, 0.9f) - 0.9f) < 1.0e-3f);
}

TEST_CASE ("Modulation : Tremolo libre à 2 Hz, Depth 50 % -> gain de 0,5 à 1", "[modulation]")
{
    auto p = modulation (0);
    set (*p, "modulation_sync", 0.0f);  // Free
    set (*p, "modulation_rate", 2.0f);
    const auto [l, r] = render (*p, 0.5f, 0.5f, 2.0);
    const auto [low, high] = range (l, 0.5, 2.0);
    INFO ("gain de " << low / 0.5f << " à " << high / 0.5f);
    CHECK (std::abs (low / 0.5f - 0.5f) < 0.03f);
    CHECK (std::abs (high / 0.5f - 1.0f) < 0.03f);
    CHECK (l == r);  // Stereo 0 : les deux canaux ensemble
}

TEST_CASE ("Modulation : Pulse calé sur le tempo (1/16 à 120 BPM : haut puis bas toutes les 62,5 ms)", "[modulation]")
{
    FakePlayHead host;
    auto p = modulation (1);  // Pulse : Square, 1/16, Depth 80 %
    p->setPlayHead (&host);
    const auto [l, r] = render (*p, 0.5f, 0.5f, 1.5, &host);

    for (int cycle = 4; cycle < 14; ++cycle)
    {
        const auto start = 0.125 * cycle;
        INFO ("cycle " << cycle);
        CHECK (range (l, start + 0.01, start + 0.05).first > 0.48f);     // première moitié : plein volume
        CHECK (range (l, start + 0.075, start + 0.115).second < 0.11f);  // seconde moitié : 1 - 0,8 = 0,2 x 0,5
    }

    p->setPlayHead (nullptr);
}

TEST_CASE ("Modulation : Auto Pan, la somme mono ne bouge pas, gauche et droite s'échangent", "[modulation][mono]")
{
    auto p = modulation (4);  // Auto Pan, 1/2
    const auto [l, r] = render (*p, 0.4f, 0.4f, 3.0);
    float maxSumError = 0.0f;

    for (size_t i = (size_t) (0.3 * defaultRate); i < l.size(); ++i)
        maxSumError = juce::jmax (maxSumError, std::abs (l[i] + r[i] - 0.8f));

    const auto [lowL, highL] = range (l, 0.3, 3.0);
    INFO ("erreur de somme " << maxSumError << ", gauche de " << lowL << " à " << highL);
    CHECK (maxSumError < 1.0e-4f);
    CHECK (highL - lowL > 0.5f);  // Depth 80 % : gauche de 0,08 à 0,72
}

TEST_CASE ("Modulation : Vibrato change la hauteur, pas le niveau", "[modulation]")
{
    auto p = modulation (2);  // Vibrato 5,5 Hz
    Source sine;
    Stats warm, s;
    process (*p, &sine, blocksFor (0.3), warm);
    process (*p, &sine, blocksFor (2.0), s);
    INFO ("niveau " << s.gainDb() << " dB");
    CHECK (std::abs (s.gainDb()) < 1.0);

    // La hauteur bouge : comparée au même réglage sans profondeur (retard fixe), la sortie diffère nettement.
    auto still = modulation (2);
    set (*still, "modulation_depth", 0.0f);
    auto moving = modulation (2);
    juce::AudioBuffer<float> a (2, defaultBlock), b (2, defaultBlock);
    juce::MidiBuffer midi;
    double phase = 0.0, diff = 0.0, ref = 0.0;

    for (int block = 0; block < blocksFor (2.0); ++block)
    {
        for (int i = 0; i < defaultBlock; ++i)
        {
            const auto v = 0.3f * (float) std::sin (juce::MathConstants<double>::twoPi * phase);
            phase += 440.0 / defaultRate;

            for (int c = 0; c < 2; ++c)
            {
                a.setSample (c, i, v);
                b.setSample (c, i, v);
            }
        }

        still->processBlock (a, midi);
        moving->processBlock (b, midi);

        if (block > blocksFor (0.3))
            for (int i = 0; i < defaultBlock; ++i)
            {
                diff += std::pow (a.getSample (0, i) - b.getSample (0, i), 2.0f);
                ref += std::pow (a.getSample (0, i), 2.0f);
            }
    }

    INFO ("écart vibrato / retard fixe : " << 10.0 * std::log10 (diff / ref) << " dB");
    CHECK (10.0 * std::log10 (diff / ref) > -10.0);
}

TEST_CASE ("Modulation : aucun mode ne clique", "[modulation][clicks]")
{
    for (int mode = 0; mode < 6; ++mode)
    {
        auto p = modulation (mode);
        set (*p, "modulation_macro", 100.0f);
        Source sine, sine2;
        Stats reference, s;
        auto plain = makeProcessor();
        process (*plain, &sine, blocksFor (2.0), reference);
        process (*p, &sine2, blocksFor (2.0), s);
        INFO ("mode " << mode << " : courbure " << s.maxCurvature << " (sans effet " << reference.maxCurvature << ")");
        CHECK (s.finite);
        CHECK (s.maxCurvature < reference.maxCurvature * 1.6f);
    }
}
