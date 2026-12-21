// Stereo Width (catalogue v9 §16, module 9) : transparent au neutre, somme mono intacte quels que soient les réglages,
// Width 0 = mono, Bass mono, Spread sur une source mono, changements sans clic.

#include "helpers/AudioTestHelpers.h"
#include "dsp/core/Svf.h"

#include <catch2/catch_test_macros.hpp>

using namespace TestAudio;

namespace
{
    // Entrée stéréo différente à gauche et à droite : accords décalés, une basse à gauche seulement, un peu de bruit.
    struct StereoSource
    {
        double phase = 0.0;
        juce::Random random { 5 };
        bool monoSource = false;

        void fill (juce::AudioBuffer<float>& buffer, int numSamples)
        {
            for (int i = 0; i < numSamples; ++i)
            {
                const auto t = phase / defaultRate;
                phase += 1.0;
                const auto twoPi = juce::MathConstants<double>::twoPi;
                const auto noise = 0.02f * (random.nextFloat() - 0.5f);
                auto l = (float) (0.3 * std::sin (twoPi * 261.6 * t) + 0.2 * std::sin (twoPi * 55.0 * t) + 0.15 * std::sin (twoPi * 3100.0 * t)) + noise;
                auto r = (float) (0.3 * std::sin (twoPi * 329.6 * t + 1.0) + 0.15 * std::sin (twoPi * 4700.0 * t)) - noise;

                if (monoSource)
                    r = l;

                buffer.setSample (0, i, l);
                buffer.setSample (1, i, r);
            }
        }
    };

    struct Result
    {
        double maxMonoError = 0.0, maxInputError = 0.0, maxSideAbs = 0.0;
        double correlation = 1.0;
        bool finite = true;
    };

    // Joue 1 s de mise en route puis 1 s mesurée ; compare la sortie à l'entrée (décalée de la latence du plugin).
    Result run (ChrysalisProcessor& p, bool monoSource = false, bool measureCorrelation = false)
    {
        StereoSource source;
        source.monoSource = monoSource;
        juce::AudioBuffer<float> buffer (2, defaultBlock);
        juce::MidiBuffer midi;
        std::vector<float> inL, inR, outL, outR;

        for (int b = 0; b < blocksFor (2.0); ++b)
        {
            source.fill (buffer, defaultBlock);

            for (int i = 0; i < defaultBlock; ++i)
            {
                inL.push_back (buffer.getSample (0, i));
                inR.push_back (buffer.getSample (1, i));
            }

            p.processBlock (buffer, midi);

            for (int i = 0; i < defaultBlock; ++i)
            {
                outL.push_back (buffer.getSample (0, i));
                outR.push_back (buffer.getSample (1, i));
            }
        }

        const auto latency = (size_t) p.getLatencySamples();
        Result r;
        double lr = 0.0, ll = 0.0, rr = 0.0;

        for (auto n = (size_t) (defaultRate * 1.0); n < outL.size(); ++n)
        {
            const auto il = (double) inL[n - latency], ir = (double) inR[n - latency];
            const auto ol = (double) outL[n], orr = (double) outR[n];
            r.finite = r.finite && std::isfinite (ol) && std::isfinite (orr);
            r.maxMonoError = juce::jmax (r.maxMonoError, std::abs ((ol + orr) - (il + ir)) * 0.5);
            r.maxInputError = juce::jmax (r.maxInputError, std::abs (ol - il), std::abs (orr - ir));
            r.maxSideAbs = juce::jmax (r.maxSideAbs, std::abs (ol - orr));
            lr += ol * orr;
            ll += ol * ol;
            rr += orr * orr;
        }

        if (measureCorrelation)
            r.correlation = lr / std::sqrt (juce::jmax (1.0e-30, ll * rr));

        return r;
    }

    // Stereo Width seul : tous les autres effets éteints (certains sont allumés par défaut).
    std::unique_ptr<ChrysalisProcessor> stereoOn()
    {
        auto p = makeProcessor();

        for (const auto& module : p->getRack().getModules())
            set (*p, module->getInfo().onParamId, module->getInfo().id == "stereo" ? 1.0f : 0.0f);

        return p;
    }
}

TEST_CASE ("Stereo Width : Natural est transparent", "[stereo]")
{
    auto p = stereoOn();
    const auto r = run (*p);
    INFO ("écart max " << r.maxInputError);
    CHECK (r.finite);
    CHECK (r.maxInputError < 1.0e-5);
}

TEST_CASE ("Stereo Width : la somme mono reste celle de l'entrée, quels que soient les réglages", "[stereo][mono]")
{
    auto reference = makeProcessor();
    const auto index = reference->getRack().indexOf ("stereo");
    const auto numModes = (int) reference->getRack().getModules()[(size_t) index]->getInfo().modes.size();

    for (int mode = 0; mode < numModes; ++mode)
        for (const auto macro : { 0.0f, 50.0f, 100.0f })
        {
            auto p = stereoOn();
            p->selectMode (index, mode);
            set (*p, "stereo_macro", macro);
            const auto r = run (*p);
            INFO ("mode " << mode << ", macro " << macro << " : écart mono max " << r.maxMonoError);
            CHECK (r.finite);
            CHECK (r.maxMonoError < 1.0e-4);
        }

    // Extrêmes : tout à fond.
    auto p = stereoOn();
    set (*p, "stereo_width", 250.0f);
    set (*p, "stereo_highwidth", 250.0f);
    set (*p, "stereo_spread", 100.0f);
    set (*p, "stereo_macro", 100.0f);
    set (*p, "stereo_bassmono", 400.0f);
    const auto r = run (*p);
    INFO ("tout à fond : écart mono max " << r.maxMonoError << ", side max " << r.maxSideAbs);
    CHECK (r.maxMonoError < 1.0e-4);
    CHECK (r.maxSideAbs < 4.0);
}

TEST_CASE ("Stereo Width : Width 0 et macro à gauche donnent du mono", "[stereo]")
{
    {
        auto p = stereoOn();
        set (*p, "stereo_width", 0.0f);
        const auto r = run (*p);
        CHECK (r.maxSideAbs < 1.0e-5);
    }
    {
        auto p = stereoOn();
        set (*p, "stereo_spread", 60.0f);
        set (*p, "stereo_macro", 0.0f);
        const auto r = run (*p);
        CHECK (r.maxSideAbs < 1.0e-5);
    }
}

TEST_CASE ("Stereo Width : Bass mono recentre les graves", "[stereo]")
{
    // Entrée : basse de 55 Hz à gauche seulement (très large dans le grave) ; on mesure le side sous 100 Hz.
    double sideLow[2] {};

    for (int on = 0; on < 2; ++on)
    {
        auto p = stereoOn();
        set (*p, "stereo_bassmono", on == 1 ? 150.0f : 0.0f);

        juce::AudioBuffer<float> buffer (2, defaultBlock);
        juce::MidiBuffer midi;
        Svf lowPass[2];
        const auto coeffs = Svf::coeffs (100.0f, defaultRate);
        double phase = 0.0;

        for (int b = 0; b < blocksFor (2.0); ++b)
        {
            for (int i = 0; i < defaultBlock; ++i)
            {
                buffer.setSample (0, i, (float) (0.5 * std::sin (juce::MathConstants<double>::twoPi * 55.0 * phase / defaultRate)));
                buffer.setSample (1, i, 0.0f);
                phase += 1.0;
            }

            p->processBlock (buffer, midi);

            if (b > blocksFor (1.0))
                for (int i = 0; i < defaultBlock; ++i)
                {
                    const auto side = 0.5f * (buffer.getSample (0, i) - buffer.getSample (1, i));
                    const auto low = lowPass[0].lowPass (lowPass[1].lowPass (side, coeffs), coeffs);
                    sideLow[on] += (double) low * low;
                }
        }
    }

    const auto reductionDb = 10.0 * std::log10 (sideLow[1] / juce::jmax (1.0e-30, sideLow[0]));
    INFO ("side sous 100 Hz : " << reductionDb << " dB avec Bass mono 150 Hz");
    CHECK (reductionDb < -20.0);
}

TEST_CASE ("Stereo Width : Spread élargit une source mono sans toucher à la somme mono", "[stereo][mono]")
{
    auto p = stereoOn();
    set (*p, "stereo_spread", 100.0f);
    const auto r = run (*p, true, true);
    INFO ("corrélation gauche / droite " << r.correlation << ", écart mono max " << r.maxMonoError);
    CHECK (r.correlation < 0.8);
    CHECK (r.maxMonoError < 1.0e-4);
}

TEST_CASE ("Stereo Width : changer de mode ou de réglage ne fait pas de clic", "[stereo][clicks]")
{
    const std::vector<std::pair<const char*, std::function<void (ChrysalisProcessor&)>>> changes {
        { "Natural -> Huge", [] (ChrysalisProcessor& q) { q.selectMode (q.getRack().indexOf ("stereo"), 2); } },
        { "Natural -> Focus", [] (ChrysalisProcessor& q) { q.selectMode (q.getRack().indexOf ("stereo"), 3); } },
        { "Bass mono on", [] (ChrysalisProcessor& q) { set (q, "stereo_bassmono", 200.0f); } },
        { "Width 0 -> 250", [] (ChrysalisProcessor& q) { set (q, "stereo_width", 250.0f); } },
        { "Balance -100", [] (ChrysalisProcessor& q) { set (q, "stereo_balance", -100.0f); } },
    };

    for (const auto& [name, change] : changes)
    {
        bool finite = true;
        const auto ratio = transitionRatio ([] (ChrysalisProcessor& q)
                                            {
                                                for (const auto& module : q.getRack().getModules())
                                                    set (q, module->getInfo().onParamId, module->getInfo().id == "stereo" ? 1.0f : 0.0f);
                                            },
                                            change, finite);
        INFO (name << " : x" << ratio);
        CHECK (finite);
        CHECK (ratio < clickThreshold);
    }
}

TEST_CASE ("Stereo Width v0.11 : Level Match ramène le niveau d'entrée en gardant la largeur", "[stereo][level]")
{
    // Source large : bruit indépendant à gauche et à droite.
    auto gainDb = [] (float level)
    {
        auto p = makeProcessor();
        set (*p, "stereo_on", 1.0f);
        set (*p, "stereo_width", 200.0f);
        set (*p, "stereo_level", level);
        juce::Random random (5);
        juce::AudioBuffer<float> buffer (2, defaultBlock);
        juce::MidiBuffer midi;
        double in = 0.0, out = 0.0;

        for (int b = 0; b < blocksFor (4.0); ++b)
        {
            for (int c = 0; c < 2; ++c)
                for (int i = 0; i < defaultBlock; ++i)
                    buffer.setSample (c, i, 0.2f * (2.0f * random.nextFloat() - 1.0f));

            const bool counted = b > blocksFor (2.0);

            for (int c = 0; c < 2; ++c)
                in += counted ? std::pow (buffer.getRMSLevel (c, 0, defaultBlock), 2.0) : 0.0;

            p->processBlock (buffer, midi);

            for (int c = 0; c < 2; ++c)
                out += counted ? std::pow (buffer.getRMSLevel (c, 0, defaultBlock), 2.0) : 0.0;
        }

        return 10.0 * std::log10 (out / in);
    };

    const auto off = gainDb (0.0f), match = gainDb (1.0f);
    INFO ("Off " << off << " dB, Match " << match << " dB");
    CHECK (off > 2.0);
    CHECK (std::abs (match) < 0.5);
}
