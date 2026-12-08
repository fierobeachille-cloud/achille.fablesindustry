// Tests de Pitch Shift : socle commun (moteur Tape = Chrysalis à l'identique), puis le moteur Spectral.
#include "Spec.h"
#include "PitchProcessor.h"
#include "../../_common/CommonTests.h"

MIX_COMMON_TESTS_REF ("Pitch Shift", makeSpec, [] { return std::make_unique<PitchShift>(); },
                      { "Octave Up", "Octave Down", "Fifth", "Fourth Down", "Sub" })

namespace
{
    // Fréquence par comptage des passages à zéro montants (canal gauche), après skip échantillons.
    double frequencyOf (const juce::AudioBuffer<float>& b, int skip)
    {
        int crossings = 0;
        float previous = 0.0f;
        for (int i = skip; i < b.getNumSamples(); ++i)
        {
            const auto x = b.getSample (0, i);
            crossings += (previous < 0.0f && x >= 0.0f) ? 1 : 0;
            previous = x;
        }
        return crossings / ((b.getNumSamples() - skip) / MixTest::rate);
    }

    juce::AudioBuffer<float> sine (double hz, int numSamples)
    {
        juce::AudioBuffer<float> b (2, numSamples);
        for (int i = 0; i < numSamples; ++i)
            for (int ch = 0; ch < 2; ++ch)
                b.setSample (ch, i, 0.4f * (float) std::sin (juce::MathConstants<double>::twoPi * hz * i / MixTest::rate));
        return b;
    }

    std::unique_ptr<PitchProcessor> spectralProcessor (int mode, float amount)
    {
        auto p = std::make_unique<PitchProcessor> (makeSpec());
        p->selectMode (mode);
        SingleTest::setParam (*p, p->getAmountParamId(), amount);
        SingleTest::setParam (*p, "pitch_mix", 100.0f);
        SingleTest::setParam (*p, "pitch_spread", 0.0f);
        SingleTest::setParam (*p, "pitch_tone", 20000.0f);
        p->setPlayConfigDetails (2, 2, MixTest::rate, MixTest::block);
        p->prepareToPlay (MixTest::rate, MixTest::block);
        SingleTest::setParam (*p, "pitch_engine", 1.0f);
        p->applyEngineChange();
        return p;
    }
}

TEST_CASE ("Pitch Shift : moteur Spectral (latence déclarée, hauteur juste, sec exact à 0 %)", "[pitch][spectral]")
{
    SECTION ("Tape : latence 0 ; Spectral : latence annoncée")
    {
        PitchProcessor p (makeSpec());
        p.setPlayConfigDetails (2, 2, MixTest::rate, MixTest::block);
        p.prepareToPlay (MixTest::rate, MixTest::block);
        CHECK (p.getLatencySamples() == 0);
        SingleTest::setParam (p, "pitch_engine", 1.0f);
        p.applyEngineChange();
        CHECK (p.getLatencySamples() > 0);
        CHECK (p.getLatencySamples() < (int) (0.25 * MixTest::rate));
        SingleTest::setParam (p, "pitch_engine", 0.0f);
        p.applyEngineChange();
        CHECK (p.getLatencySamples() == 0);
    }

    SECTION ("octave haute, quinte, octave basse : fréquence mesurée")
    {
        const std::pair<int, double> cases[] = { { 0, 2.0 }, { 2, std::pow (2.0, 7.0 / 12.0) }, { 1, 0.5 } };
        for (const auto& [mode, ratio] : cases)
        {
            auto p = spectralProcessor (mode, 100.0f);
            auto b = sine (330.0, (int) MixTest::rate * 3);
            SingleTest::process (*p, b);
            INFO ("mode " << mode);
            CHECK (SingleTest::allFinite (b));
            CHECK (std::abs (frequencyOf (b, p->getLatencySamples() + (int) MixTest::rate / 2) / (330.0 * ratio) - 1.0) < 0.02);
        }
    }

    SECTION ("Amount 0 % = sec exact, décalé de la latence")
    {
        auto p = spectralProcessor (0, 0.0f);
        const auto in = MixTest::material ((int) MixTest::rate * 2);
        auto out = in;
        SingleTest::process (*p, out);
        REQUIRE (p->getLatencySamples() > 0);
        CHECK (SingleTest::maxAbsDiff (in, out, p->getLatencySamples()) < 1.0e-6f);
    }
}
