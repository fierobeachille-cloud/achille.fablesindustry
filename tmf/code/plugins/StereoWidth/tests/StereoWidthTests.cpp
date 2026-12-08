// Tests de Stereo Width : socle commun (Level sur Off = Chrysalis à l'identique), puis l'option Level = Match.
#include "Spec.h"
#include "../../_common/CommonTests.h"

MIX_COMMON_TESTS_REF ("Stereo Width", makeSpec, [] { return std::make_unique<StereoWidth>(); },
                      { "Natural", "Wide", "Huge", "Focus", "Mono Bass", "Air" })

namespace
{
    double powerOf (const juce::AudioBuffer<float>& b, int from)
    {
        double e = 0.0;
        for (int ch = 0; ch < 2; ++ch)
            for (int i = from; i < b.getNumSamples(); ++i)
                e += (double) b.getSample (ch, i) * b.getSample (ch, i);
        return e;
    }

    // Stéréo large et décorrélée : élargir la fait monter.
    juce::AudioBuffer<float> wideNoise (int numSamples)
    {
        auto b = SingleTest::noise (numSamples, 7);
        auto c = SingleTest::noise (numSamples, 8);
        for (int i = 0; i < numSamples; ++i)
            b.setSample (1, i, 0.5f * b.getSample (0, i) + 0.5f * c.getSample (1, i));
        return b;
    }

    double gainDbFor (int mode, bool match)
    {
        SingleProcessor p (makeSpec());
        p.selectMode (mode);
        SingleTest::setParam (p, "stereo_level", match ? 1.0f : 0.0f);
        p.setPlayConfigDetails (2, 2, MixTest::rate, MixTest::block);
        p.prepareToPlay (MixTest::rate, MixTest::block);
        const auto in = wideNoise ((int) MixTest::rate * 4);
        auto out = in;
        SingleTest::process (p, out);
        const auto from = (int) MixTest::rate * 2;  // après la mise en place du gain
        return 10.0 * std::log10 (powerOf (out, from) / powerOf (in, from));
    }
}

TEST_CASE ("Stereo Width : Level = Match ramène le niveau de sortie à celui de l'entrée", "[width][level]")
{
    const auto huge = 2;
    const auto rawGain = gainDbFor (huge, false);
    const auto matchedGain = gainDbFor (huge, true);
    CHECK (rawGain > 1.0);                     // Huge monte bien le niveau sans correction
    CHECK (std::abs (matchedGain) < 0.5);      // corrigé : moins de 0,5 dB d'écart
}
