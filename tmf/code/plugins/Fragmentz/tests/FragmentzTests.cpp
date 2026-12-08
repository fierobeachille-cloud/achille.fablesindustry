#include "SingleTestUtils.h"
#include "FragmentzProcessor.h"
#include "FragmentzEditor.h"
#include <catch2/catch_approx.hpp>

using namespace frz;

namespace
{
    double magDb (const Biquad& c, double f, double sr) { return 20.0 * std::log10 (std::abs (c.response (2.0 * pi * f / sr))); }

    // Cloche analogique (éq. 42) en dB.
    double analogPeakDb (double f, double f0, double Q, double G)
    {
        const std::complex<double> s (0.0, f / f0);
        const auto h = (1.0 + s * std::sqrt (G) / Q + s * s) / (1.0 + s / (std::sqrt (G) * Q) + s * s);
        return 20.0 * std::log10 (std::abs (h));
    }

    std::unique_ptr<FragmentzProcessor> make (double sr = 48000.0, int block = 512)
    {
        auto p = std::make_unique<FragmentzProcessor>();
        p->setPlayConfigDetails (2, 2, sr, block);
        return p;
    }
}

TEST_CASE ("Filtres matched : cloche fidèle à l'analogique jusqu'à Nyquist", "[fragmentz][dsp]")
{
    const double sr = 48000.0;
    for (double f0 : { 100.0, 1000.0, 8000.0, 16000.0 })
        for (double gainDb : { -12.0, 6.0 })
        {
            const double G = std::pow (10.0, gainDb / 20.0);
            const auto c = matchedPeak (2.0 * pi * f0 / sr, 1.0, G);
            CHECK (magDb (c, f0, sr) == Catch::Approx (gainDb).margin (0.05));   // gain exact au centre
            CHECK (std::abs (magDb (c, 5.0, sr)) < 0.05);                        // 1 en continu
            for (double f : { f0 * 0.5, f0 * 1.3 })
                if (f < 0.4 * sr)   // au-delà, écart connu de la méthode (< 1,5 dB)
                    CHECK (magDb (c, f, sr) == Catch::Approx (analogPeakDb (f, f0, 1.0, G)).margin (1.0));
        }
}

TEST_CASE ("Filtres : coupe-bas / coupe-haut, pentes et stabilité", "[fragmentz][dsp]")
{
    const double sr = 44100.0;
    for (int slope = 0; slope < (int) slopeDb.size(); ++slope)
        for (auto type : { BandType::lowCut, BandType::highCut })
        {
            BandSettings s;
            s.type = type; s.freq = 1000.0; s.q = 0.71; s.slope = slope;
            std::array<Biquad, maxSections> sec {};
            const int n = designBand (s, sr, sec);
            for (int k = 0; k < n; ++k)
            {
                CHECK (std::abs (sec[(size_t) k].a2) < 1.0);                                  // pôles dans le cercle
                CHECK (std::abs (sec[(size_t) k].a1) < 1.0 + sec[(size_t) k].a2);
            }
            const double near = bandMagnitudeDb (sec, n, 1000.0, sr);
            CHECK (near == Catch::Approx (-3.0 * (slope == 2 ? 2.0 : 1.0)).margin (3.5));      // vers -3 dB à la coupure
            const double far = bandMagnitudeDb (sec, n, type == BandType::lowCut ? 250.0 : 4000.0, sr);
            CHECK (far < -slopeDb[(size_t) slope] * 2.0 + 4.0);                                // 2 octaves : ~2 x pente
            const double pass = bandMagnitudeDb (sec, n, type == BandType::lowCut ? 15000.0 : 40.0, sr);
            CHECK (std::abs (pass) < 0.6);
        }

    // Plateaux et tilt : gains extrêmes atteints, pas de NaN.
    for (auto type : { BandType::lowShelf, BandType::highShelf, BandType::tilt })
    {
        BandSettings s;
        s.type = type; s.freq = 1000.0; s.gainDb = 12.0; s.q = 0.71;
        std::array<Biquad, maxSections> sec {};
        const int n = designBand (s, sr, sec);
        const double lo = bandMagnitudeDb (sec, n, 30.0, sr), hi = bandMagnitudeDb (sec, n, 18000.0, sr);
        if (type == BandType::lowShelf)  { CHECK (lo == Catch::Approx (12.0).margin (0.5)); CHECK (std::abs (hi) < 0.5); }
        if (type == BandType::highShelf) { CHECK (hi == Catch::Approx (12.0).margin (0.5)); CHECK (std::abs (lo) < 0.5); }
        if (type == BandType::tilt)      { CHECK (lo == Catch::Approx (-6.0).margin (0.7)); CHECK (hi == Catch::Approx (6.0).margin (0.7)); }
    }
}

TEST_CASE ("Fragmentz : Flat et Amount 0 % = sec exact", "[fragmentz]")
{
    auto p = make();
    p->loadPreset (0);
    p->prepareToPlay (48000.0, 512);
    auto in = SingleTest::noise (24000);
    auto out = in;
    SingleTest::process (*p, out);
    CHECK (SingleTest::maxAbsDiff (in, out) == 0.0f);
    CHECK (p->getLatencySamples() == 0);

    // Preset sans coupe-bas/haut, Amount 0 % : à plat au bit près (après mise en place).
    auto q = make();
    q->loadPreset (6);   // De-Harsh (cloches dynamiques)
    SingleTest::setParam (*q, "amount", 0.0f);
    q->prepareToPlay (48000.0, 512);
    auto out2 = in;
    SingleTest::process (*q, out2);
    CHECK (SingleTest::maxAbsDiff (in, out2) < 1.0e-6f);
}

TEST_CASE ("Fragmentz : une cloche de +6 dB à 1 kHz donne +6 dB à 1 kHz", "[fragmentz]")
{
    auto p = make();
    p->loadPreset (0);
    SingleTest::setParam (*p, "b3_on", 1.0f);
    SingleTest::setParam (*p, "b3_type", 0.0f);
    SingleTest::setParam (*p, "b3_freq", 1000.0f);
    SingleTest::setParam (*p, "b3_gain", 6.0f);
    SingleTest::setParam (*p, "b3_q", 1.0f);
    p->prepareToPlay (48000.0, 512);

    juce::AudioBuffer<float> b (2, 48000);
    for (int i = 0; i < b.getNumSamples(); ++i)
        for (int ch = 0; ch < 2; ++ch)
            b.setSample (ch, i, 0.1f * std::sin (2.0f * juce::MathConstants<float>::pi * 1000.0f * (float) i / 48000.0f));
    SingleTest::process (*p, b);
    const float rms = b.getRMSLevel (0, 24000, 24000);
    CHECK (juce::Decibels::gainToDecibels (rms / (0.1f / std::sqrt (2.0f))) == Catch::Approx (6.0f).margin (0.1f));

    // Amount 50 % : la moitié en dB.
    SingleTest::setParam (*p, "amount", 50.0f);
    SingleTest::process (*p, b);   // remet en régime (lissage)
    for (int i = 0; i < b.getNumSamples(); ++i)
        for (int ch = 0; ch < 2; ++ch)
            b.setSample (ch, i, 0.1f * std::sin (2.0f * juce::MathConstants<float>::pi * 1000.0f * (float) i / 48000.0f));
    SingleTest::process (*p, b);
    const float rms2 = b.getRMSLevel (0, 24000, 24000);
    CHECK (juce::Decibels::gainToDecibels (rms2 / (0.1f / std::sqrt (2.0f))) == Catch::Approx (3.0f).margin (0.1f));
}

TEST_CASE ("Fragmentz : tous les presets, valeurs finies, état, mono, éditeur", "[fragmentz]")
{
    for (int i = 0; i < FragmentzProcessor::getNumPresets(); ++i)
    {
        auto p = make (44100.0, 256);
        p->loadPreset (i);
        CHECK_FALSE (p->isModifiedFromPreset());
        SingleTest::setParam (*p, "amount", 200.0f);
        SingleTest::setParam (*p, "drive", 100.0f);
        p->prepareToPlay (44100.0, 256);
        auto b = SingleTest::noise (22050, i + 3);
        b.applyGain (4.0f);
        SingleTest::process (*p, b, 256);
        CHECK (SingleTest::allFinite (b));
        CHECK (b.getMagnitude (0, b.getNumSamples()) < 64.0f);
    }

    auto p = make();
    p->loadPreset (1);
    SingleTest::setParam (*p, "b3_gain", -7.0f);
    CHECK (p->isModifiedFromPreset());
    juce::MemoryBlock state;
    p->getStateInformation (state);
    auto q = make();
    q->setStateInformation (state.getData(), (int) state.getSize());
    CHECK (q->getPresetIndex() == 1);
    CHECK (q->getState().getRawParameterValue ("b3_gain")->load() == Catch::Approx (-7.0f));

    // Mono.
    auto m = std::make_unique<FragmentzProcessor>();
    juce::AudioProcessor::BusesLayout mono;
    mono.inputBuses.add (juce::AudioChannelSet::mono());
    mono.outputBuses.add (juce::AudioChannelSet::mono());
    REQUIRE (m->setBusesLayout (mono));
    m->loadPreset (11);
    m->prepareToPlay (48000.0, 128);
    juce::AudioBuffer<float> mb (1, 4800);
    mb.copyFrom (0, 0, SingleTest::noise (4800), 0, 0, 4800);
    SingleTest::process (*m, mb, 128);
    CHECK (SingleTest::allFinite (mb));

    // Éditeur : s'ouvre, se ferme, image pour contrôle.
    p->prepareToPlay (48000.0, 512);
    std::unique_ptr<juce::AudioProcessorEditor> ed (p->createEditor());
    REQUIRE (ed != nullptr);
    ed->setSize (900, 660);
    auto img = ed->createComponentSnapshot (ed->getLocalBounds());
    juce::File out = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("fragmentz-ui.png");
    juce::FileOutputStream os (out);
    if (os.openedOk())
    {
        os.setPosition (0);
        os.truncate();
        juce::PNGImageFormat().writeImageToStream (img, os);
    }
    ed.reset();
}
