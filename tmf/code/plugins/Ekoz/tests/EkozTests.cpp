#include "SingleTestUtils.h"
#include "EkozProcessor.h"
#include "EkozEditor.h"
#include <catch2/catch_approx.hpp>

namespace
{
    std::unique_ptr<EkozProcessor> make (double sr = 48000.0, int block = 512)
    {
        auto p = std::make_unique<EkozProcessor>();
        p->setPlayConfigDetails (2, 2, sr, block);
        return p;
    }

    juce::AudioBuffer<float> impulse (int n)
    {
        juce::AudioBuffer<float> b (2, n);
        b.clear();
        b.setSample (0, 0, 1.0f);
        b.setSample (1, 0, 1.0f);
        return b;
    }

    int firstPeakAfter (const juce::AudioBuffer<float>& b, int from, float thr)
    {
        for (int i = from; i < b.getNumSamples(); ++i)
            if (std::abs (b.getSample (0, i)) > thr)
                return i;
        return -1;
    }
}

TEST_CASE ("Ekoz : Amount 0 % = sec exact, sans latence", "[ekoz]")
{
    for (int preset = 0; preset < EkozProcessor::getNumPresets(); ++preset)
    {
        auto p = make();
        p->loadPreset (preset);
        SingleTest::setParam (*p, "amount", 0.0f);
        p->prepareToPlay (48000.0, 512);
        auto in = SingleTest::noise (24000, preset + 1);
        auto out = in;
        SingleTest::process (*p, out);
        CHECK (SingleTest::maxAbsDiff (in, out) == 0.0f);
        CHECK (p->getLatencySamples() == 0);
    }
}

TEST_CASE ("Ekoz : l'écho tombe au temps réglé (1/4 à 120 BPM = 500 ms ; 110 ms libre)", "[ekoz]")
{
    auto p = make();
    p->loadPreset (5);   // Clean Quarter : numérique, 1/4
    SingleTest::setParam (*p, "amount", 100.0f);
    p->prepareToPlay (48000.0, 512);
    auto b = impulse (48000);
    SingleTest::process (*p, b);
    const int at = firstPeakAfter (b, 10, 0.05f);
    CHECK (at == Catch::Approx (24000).margin (8));

    auto q = make();
    q->loadPreset (1);   // Slapback 57 : 110 ms
    SingleTest::setParam (*q, "amount", 100.0f);
    SingleTest::setParam (*q, "age", 0.0f);
    q->prepareToPlay (48000.0, 512);
    auto c = impulse (24000);
    SingleTest::process (*q, c);
    CHECK (firstPeakAfter (c, 10, 0.02f) == Catch::Approx (5280).margin (30));
}

TEST_CASE ("Ekoz : Amount proportionnel (plus d'Amount = échos plus forts et plus longs)", "[ekoz]")
{
    float energy[3] {};
    const float amounts[3] { 25.0f, 50.0f, 100.0f };
    for (int k = 0; k < 3; ++k)
    {
        auto p = make();
        p->loadPreset (5);
        SingleTest::setParam (*p, "amount", amounts[k]);
        p->prepareToPlay (48000.0, 512);
        auto b = impulse (48000 * 4);
        SingleTest::process (*p, b);
        energy[k] = b.getRMSLevel (0, 100, b.getNumSamples() - 100);
    }
    CHECK (energy[0] < energy[1]);
    CHECK (energy[1] < energy[2]);
}

TEST_CASE ("Ekoz : stable au maximum, tous moteurs ; changement de temps sans clic", "[ekoz]")
{
    for (int preset = 0; preset < EkozProcessor::getNumPresets(); ++preset)
    {
        auto p = make (44100.0, 256);
        p->loadPreset (preset);
        SingleTest::setParam (*p, "amount", 100.0f);
        SingleTest::setParam (*p, "repeats", 100.0f);
        SingleTest::setParam (*p, "age", 100.0f);
        SingleTest::setParam (*p, "output", 12.0f);
        p->prepareToPlay (44100.0, 256);
        auto b = SingleTest::noise (44100 * 3, preset + 7);
        b.applyGain (4.0f);
        SingleTest::process (*p, b, 256);
        CHECK (SingleTest::allFinite (b));
        CHECK (b.getMagnitude (0, b.getNumSamples()) < 16.0f);
    }

    // Sinus continu, on change le temps en plein jeu : le temps glisse (bande), pas de saut brutal.
    auto p = make();
    p->loadPreset (8);   // Worn Cassette
    SingleTest::setParam (*p, "amount", 100.0f);
    p->prepareToPlay (48000.0, 256);
    juce::AudioBuffer<float> b (2, 48000 * 2);
    for (int i = 0; i < b.getNumSamples(); ++i)
        for (int ch = 0; ch < 2; ++ch)
            b.setSample (ch, i, 0.3f * std::sin (2.0f * juce::MathConstants<float>::pi * 220.0f * (float) i / 48000.0f));
    juce::MidiBuffer midi;
    float maxJump = 0.0f;
    float prev = 0.0f;
    for (int start = 0; start < b.getNumSamples(); start += 256)
    {
        if (start == 48000) SingleTest::setParam (*p, "division", 9.0f);   // 1/8 -> 1/2
        juce::AudioBuffer<float> view (b.getArrayOfWritePointers(), 2, start, 256);
        p->processBlock (view, midi);
        for (int i = 0; i < 256; ++i)
        {
            const float v = view.getSample (0, i);
            if (start > 2000) maxJump = std::max (maxJump, std::abs (v - prev));
            prev = v;
        }
    }
    CHECK (maxJump < 0.25f);   // pente max d'un sinus 220 Hz ~0,03/éch. x niveaux cumulés : pas de marche
}

TEST_CASE ("Ekoz : presets, état, mono, éditeur", "[ekoz]")
{
    auto p = make();
    p->loadPreset (3);
    CHECK_FALSE (p->isModifiedFromPreset());
    SingleTest::setParam (*p, "age", 12.0f);
    CHECK (p->isModifiedFromPreset());
    juce::MemoryBlock st;
    p->getStateInformation (st);
    auto q = make();
    q->setStateInformation (st.getData(), (int) st.getSize());
    CHECK (q->getPresetIndex() == 3);
    CHECK (q->getState().getRawParameterValue ("age")->load() == Catch::Approx (12.0f));

    auto m = std::make_unique<EkozProcessor>();
    juce::AudioProcessor::BusesLayout mono;
    mono.inputBuses.add (juce::AudioChannelSet::mono());
    mono.outputBuses.add (juce::AudioChannelSet::mono());
    REQUIRE (m->setBusesLayout (mono));
    m->loadPreset (2);
    SingleTest::setParam (*m, "amount", 100.0f);
    m->prepareToPlay (48000.0, 128);
    juce::AudioBuffer<float> mb (1, 9600);
    mb.copyFrom (0, 0, SingleTest::noise (9600), 0, 0, 9600);
    SingleTest::process (*m, mb, 128);
    CHECK (SingleTest::allFinite (mb));

    p->prepareToPlay (48000.0, 512);
    std::unique_ptr<juce::AudioProcessorEditor> ed (p->createEditor());
    REQUIRE (ed != nullptr);
    auto img = ed->createComponentSnapshot (ed->getLocalBounds());
    juce::File out = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("ekoz-ui.png");
    out.deleteFile();
    juce::FileOutputStream os (out);
    if (os.openedOk())
        juce::PNGImageFormat().writeImageToStream (img, os);
}
