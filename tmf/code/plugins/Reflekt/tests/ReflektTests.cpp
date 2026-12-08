#include "SingleTestUtils.h"
#include "ReflektProcessor.h"
#include "ReflektEditor.h"
#include <catch2/catch_approx.hpp>

namespace
{
    std::unique_ptr<ReflektProcessor> make (double sr = 48000.0, int block = 512)
    {
        auto p = std::make_unique<ReflektProcessor>();
        p->setPlayConfigDetails (2, 2, sr, block);
        return p;
    }

    // Temps (s) pour que l'énergie de la queue baisse de 30 dB (fenêtres de 50 ms), x 2 = estimation du T60.
    double measureT60 (ReflektProcessor& p, double sr)
    {
        juce::AudioBuffer<float> b (2, (int) (sr * 14.0));
        b.clear();
        for (int i = 0; i < (int) (0.01 * sr); ++i)
            for (int ch = 0; ch < 2; ++ch)
                b.setSample (ch, i, (juce::Random::getSystemRandom().nextFloat() - 0.5f));
        SingleTest::process (p, b);
        const int win = (int) (0.05 * sr);
        auto energyAt = [&] (int start) { return b.getRMSLevel (0, start, win) + 1.0e-12f; };
        int peakStart = 0; float peak = 0.0f;
        for (int s = (int) (0.01 * sr); s < (int) (0.5 * sr); s += win)
            if (energyAt (s) > peak) { peak = energyAt (s); peakStart = s; }
        for (int s = peakStart; s + win < b.getNumSamples(); s += win / 2)
            if (juce::Decibels::gainToDecibels (energyAt (s) / peak) < -30.0f)
                return 2.0 * (s - peakStart) / sr;
        return 99.0;
    }
}

TEST_CASE ("Reflekt : Amount 0 % = sec exact, sans latence", "[reflekt]")
{
    for (int preset = 0; preset < ReflektProcessor::getNumPresets(); ++preset)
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

TEST_CASE ("Reflekt : le déclin mesuré suit Decay (hall et plaque)", "[reflekt]")
{
    for (int space : { 0, 1 })
        for (float decay : { 1.0f, 3.0f })
        {
            auto p = make();
            p->loadPreset (space == 0 ? 1 : 3);
            SingleTest::setParam (*p, "amount", 100.0f);
            SingleTest::setParam (*p, "decay", decay);
            SingleTest::setParam (*p, "bass", 1.0f);
            SingleTest::setParam (*p, "damping", 1.0f);
            SingleTest::setParam (*p, "predelay", 0.0f);
            p->prepareToPlay (48000.0, 512);
            const double t60 = measureT60 (*p, 48000.0);
            UNSCOPED_INFO ("space " << space << " decay " << decay << " mesuré " << t60);
            CHECK (t60 == Catch::Approx (decay).epsilon (0.35));
        }
}

TEST_CASE ("Reflekt : Amount proportionnel, stabilité, freeze", "[reflekt]")
{
    float rms[3] {};
    const float amounts[3] { 20.0f, 50.0f, 100.0f };
    for (int k = 0; k < 3; ++k)
    {
        auto p = make();
        p->loadPreset (2);
        SingleTest::setParam (*p, "amount", amounts[k]);
        p->prepareToPlay (48000.0, 512);
        juce::AudioBuffer<float> b (2, 48000 * 3);
        b.clear();
        b.setSample (0, 0, 1.0f); b.setSample (1, 0, 1.0f);
        SingleTest::process (*p, b);
        rms[k] = b.getRMSLevel (0, 100, b.getNumSamples() - 100);
    }
    CHECK (rms[0] < rms[1]);
    CHECK (rms[1] < rms[2]);

    for (int preset = 0; preset < ReflektProcessor::getNumPresets(); ++preset)
    {
        auto p = make (44100.0, 256);
        p->loadPreset (preset);
        SingleTest::setParam (*p, "amount", 100.0f);
        SingleTest::setParam (*p, "decay", 20.0f);
        SingleTest::setParam (*p, "bass", 2.0f);
        SingleTest::setParam (*p, "damping", 1.0f);
        SingleTest::setParam (*p, "size", 100.0f);
        SingleTest::setParam (*p, "modulation", 100.0f);
        p->prepareToPlay (44100.0, 256);
        auto b = SingleTest::noise (44100 * 4, preset + 11);
        b.applyGain (4.0f);
        SingleTest::process (*p, b, 256);
        CHECK (SingleTest::allFinite (b));
        CHECK (b.getMagnitude (0, b.getNumSamples()) < 32.0f);
    }

    // Freeze : la queue tient sans exploser.
    auto p = make();
    p->loadPreset (3);
    SingleTest::setParam (*p, "amount", 100.0f);
    p->prepareToPlay (48000.0, 512);
    auto b = SingleTest::noise (24000);
    SingleTest::process (*p, b);
    SingleTest::setParam (*p, "freeze", 1.0f);
    juce::AudioBuffer<float> silence (2, 48000 * 6);
    silence.clear();
    SingleTest::process (*p, silence);
    const float early = silence.getRMSLevel (0, 48000, 48000), late = silence.getRMSLevel (0, 48000 * 5, 48000);
    CHECK (late > early * 0.5f);
    CHECK (late < early * 2.0f);
    CHECK (SingleTest::allFinite (silence));
}

TEST_CASE ("Reflekt : presets, état, mono, éditeur", "[reflekt]")
{
    auto p = make();
    p->loadPreset (4);
    CHECK_FALSE (p->isModifiedFromPreset());
    SingleTest::setParam (*p, "tone", 80.0f);
    CHECK (p->isModifiedFromPreset());
    juce::MemoryBlock st;
    p->getStateInformation (st);
    auto q = make();
    q->setStateInformation (st.getData(), (int) st.getSize());
    CHECK (q->getPresetIndex() == 4);
    CHECK (q->getState().getRawParameterValue ("tone")->load() == Catch::Approx (80.0f));

    auto m = std::make_unique<ReflektProcessor>();
    juce::AudioProcessor::BusesLayout mono;
    mono.inputBuses.add (juce::AudioChannelSet::mono());
    mono.outputBuses.add (juce::AudioChannelSet::mono());
    REQUIRE (m->setBusesLayout (mono));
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
    juce::File out = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("reflekt-ui.png");
    out.deleteFile();
    juce::FileOutputStream os (out);
    if (os.openedOk())
        juce::PNGImageFormat().writeImageToStream (img, os);
}
