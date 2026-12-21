// Pumper (catalogue v9 §16, module 6) : forme de la courbe, calage sur le tempo de l'hôte, horloge propre à l'arrêt,
// macro Pump, pas de clic (Square compris), transparent à profondeur nulle.

#include "helpers/AudioTestHelpers.h"
#include "dsp/modules/Pumper.h"

#include <catch2/catch_test_macros.hpp>

using namespace TestAudio;

namespace
{
    struct FakePlayHead : juce::AudioPlayHead
    {
        double bpm = 120.0, ppq = 0.0;
        bool playing = true;

        juce::Optional<PositionInfo> getPosition() const override
        {
            PositionInfo info;
            info.setBpm (bpm);
            info.setPpqPosition (ppq);
            info.setIsPlaying (playing);
            info.setTimeSignature (juce::AudioPlayHead::TimeSignature { 4, 4 });
            return info;
        }
    };

    // Enveloppe de gain : un signal constant (DC 0,5) traverse le Pumper seul ; la sortie / 0,5 = le gain appliqué.
    // Le DC laisse passer le gain exact (le Pumper ne filtre rien). Latence du plugin retirée.
    std::vector<float> gainEnvelope (ChrysalisProcessor& p, double seconds, FakePlayHead* host = nullptr)
    {
        juce::AudioBuffer<float> buffer (2, defaultBlock);
        juce::MidiBuffer midi;
        std::vector<float> gains;

        for (int b = 0; b < blocksFor (seconds); ++b)
        {
            for (int c = 0; c < 2; ++c)
                for (int i = 0; i < defaultBlock; ++i)
                    buffer.setSample (c, i, 0.5f);

            p.processBlock (buffer, midi);

            if (host != nullptr)
                host->ppq += defaultBlock / defaultRate * host->bpm / 60.0;

            for (int i = 0; i < defaultBlock; ++i)
                gains.push_back (buffer.getSample (0, i) / 0.5f);
        }

        gains.erase (gains.begin(), gains.begin() + juce::jmin ((std::ptrdiff_t) gains.size(), (std::ptrdiff_t) p.getLatencySamples()));
        return gains;
    }

    std::unique_ptr<ChrysalisProcessor> pumper (int mode)
    {
        auto p = makeProcessor();
        set (*p, "pumper_on", 1.0f);
        p->selectMode (p->getRack().indexOf ("pumper"), mode);
        set (*p, "pumper_division", 2.0f);  // 1/4
        return p;
    }

    float minIn (const std::vector<float>& g, double from, double to)
    {
        auto m = 10.0f;

        for (auto i = (size_t) (from * defaultRate); i < juce::jmin (g.size(), (size_t) (to * defaultRate)); ++i)
            m = juce::jmin (m, g[i]);

        return m;
    }

    // Début du creux : premier instant de [from, to] où le gain passe sous 0,6.
    double timeOfMin (const std::vector<float>& g, double from, double to)
    {
        for (auto i = (size_t) (from * defaultRate); i < juce::jmin (g.size(), (size_t) (to * defaultRate)); ++i)
            if (g[i] < 0.6f)
                return (double) i / defaultRate;

        return -1.0;
    }
}

TEST_CASE ("Pumper : courbe Classic, un creux par noire à 120 BPM, calé sur l'hôte", "[pumper]")
{
    FakePlayHead host;
    host.ppq = 0.0;
    auto p = pumper (0);
    p->setPlayHead (&host);

    const auto g = gainEnvelope (*p, 3.0, &host);

    // Un creux à chaque temps (0,5 s) : profondeur 80 % -> gain 0,2 ; le volume revient à 1 avant le temps suivant.
    for (int beat = 1; beat < 5; ++beat)
    {
        const auto start = 0.5 * beat;
        INFO ("temps " << beat);
        CHECK (minIn (g, start - 0.02, start + 0.05) < 0.25f);
        CHECK (std::abs (timeOfMin (g, start - 0.1, start + 0.1) - start) < 0.003);
        CHECK (minIn (g, start + 0.42, start + 0.48) > 0.97f);  // Release 70 % : plein volume à la fin du temps
    }

    p->setPlayHead (nullptr);
}

TEST_CASE ("Pumper : décalage de l'hôte suivi (ppq), Offset et divisions", "[pumper]")
{
    FakePlayHead host;
    host.ppq = 0.5;  // on démarre au milieu d'un temps : le prochain creux est dans 0,25 s
    auto p = pumper (0);
    p->setPlayHead (&host);
    auto g = gainEnvelope (*p, 1.2, &host);
    CHECK (std::abs (timeOfMin (g, 0.1, 0.4) - 0.25) < 0.003);

    // 1/8 : deux creux par noire.
    host.ppq = 0.0;
    set (*p, "pumper_division", 1.0f);
    g = gainEnvelope (*p, 1.2, &host);
    CHECK (std::abs (timeOfMin (g, 0.2, 0.3) - 0.25) < 0.003);

    // Offset 50 % (en 1/4) : le creux arrive au contretemps.
    host.ppq = 0.0;
    set (*p, "pumper_division", 2.0f);
    set (*p, "pumper_offset", 50.0f);
    gainEnvelope (*p, 0.3, &host);  // le lissage de l'Offset (50 ms) se pose
    host.ppq = 0.0;
    g = gainEnvelope (*p, 1.2, &host);
    CHECK (std::abs (timeOfMin (g, 0.1, 0.4) - 0.25) < 0.003);
    p->setPlayHead (nullptr);
}

TEST_CASE ("Pumper : à l'arrêt, continue sur sa propre horloge ; macro Pump et profondeur nulle", "[pumper]")
{
    // Sans hôte : 120 BPM par défaut, le pompage continue.
    {
        auto p = pumper (0);
        const auto g = gainEnvelope (*p, 2.0);
        CHECK (minIn (g, 0.4, 1.6) < 0.3f);
    }

    // Macro Pump : 0 = rien, 100 = deux fois la profondeur (bornée à 100 %).
    {
        auto p = pumper (3);  // Glue : profondeur 35 %
        set (*p, "pumper_macro", 0.0f);
        auto g = gainEnvelope (*p, 1.5);
        CHECK (minIn (g, 0.5, 1.5) > 0.99f);

        set (*p, "pumper_macro", 100.0f);
        g = gainEnvelope (*p, 1.5);
        CHECK (std::abs (minIn (g, 0.5, 1.5) - 0.3f) < 0.05f);  // 70 % de profondeur
    }
}

TEST_CASE ("Pumper : pas de clic, même en Choppy (Square), toutes divisions", "[pumper][clicks]")
{
    for (int mode = 0; mode < 5; ++mode)
        for (const auto division : { 0.0f, 2.0f, 4.0f })
        {
            auto p = pumper (mode);
            set (*p, "pumper_division", division);
            Source sine;
            Stats reference, s;

            // Référence : la même sinusoïde sans Pumper (courbure naturelle du signal).
            auto plain = makeProcessor();
            process (*plain, &sine, blocksFor (2.0), reference);
            Source sine2;
            process (*p, &sine2, blocksFor (2.0), s);

            INFO ("mode " << mode << ", division " << division << " : courbure " << s.maxCurvature << " (sans Pumper "
                          << reference.maxCurvature << ")");
            CHECK (s.finite);
            CHECK (s.maxCurvature < reference.maxCurvature * 1.5f);
        }
}

TEST_CASE ("Pumper : courbes (Exponential selon Tension, Sine, Square)", "[pumper]")
{
    CHECK (Pumper::curve (0, 0.0f, 0.5f) == 0.5f);
    CHECK (Pumper::curve (0, 0.5f, 0.5f) < 0.3f);   // tension positive : reste bas plus longtemps
    CHECK (Pumper::curve (0, -0.5f, 0.5f) > 0.7f);  // négative : remonte vite
    CHECK (std::abs (Pumper::curve (1, 0.0f, 0.5f) - 0.5f) < 1.0e-5f);
    CHECK (Pumper::curve (2, 0.0f, 0.99f) == 0.0f);
    CHECK (Pumper::curve (2, 0.0f, 1.0f) == 1.0f);

    for (const auto shape : { 0, 1, 2 })
    {
        CHECK (Pumper::curve (shape, 0.4f, 0.0f) < 1.0e-5f);
        CHECK (std::abs (Pumper::curve (shape, 0.4f, 1.0f) - 1.0f) < 1.0e-5f);
    }
}
