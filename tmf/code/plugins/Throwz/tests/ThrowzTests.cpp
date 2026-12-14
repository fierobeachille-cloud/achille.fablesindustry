#include "SingleTestUtils.h"
#include "ThrowzProcessor.h"
#include "ThrowzEditor.h"

namespace
{
    constexpr double sr = 48000.0;

    std::unique_ptr<ThrowzProcessor> make (int preset = 0, double rate = sr, int block = 512)
    {
        auto p = std::make_unique<ThrowzProcessor>();
        p->setPlayConfigDetails (2, 2, rate, block);
        p->loadPreset (preset);
        p->prepareToPlay (rate, block);
        return p;
    }

    float rms (const juce::AudioBuffer<float>& b, int start, int len)
    {
        return 0.5f * (b.getRMSLevel (0, start, len) + b.getRMSLevel (1, start, len));
    }

    // Voix simulée : 0,5 s de bruit, puis silence. THROW tenu pendant la seconde moitié du mot. Renvoie la sortie.
    juce::AudioBuffer<float> throwWord (ThrowzProcessor& p, double seconds = 4.0, int block = 512)
    {
        auto b = SingleTest::noise ((int) (seconds * sr), 7);
        const int word = (int) (0.5 * sr);
        for (int ch = 0; ch < 2; ++ch)
            b.clear (ch, word, b.getNumSamples() - word);
        juce::MidiBuffer midi;
        for (int start = 0; start < b.getNumSamples(); start += block)
        {
            const int n = juce::jmin (block, b.getNumSamples() - start);
            SingleTest::setParam (p, "throw", start >= word / 2 && start < word ? 1.0f : 0.0f);
            juce::AudioBuffer<float> view (b.getArrayOfWritePointers(), 2, start, n);
            p.processBlock (view, midi);
        }
        return b;
    }
}

TEST_CASE ("Throwz : sans throw, sortie sèche exacte et aucune latence", "[throwz]")
{
    for (int preset = 0; preset < ThrowzProcessor::getNumPresets(); ++preset)
    {
        auto p = make (preset);
        SingleTest::setParam (*p, "always", 0.0f);
        auto in = SingleTest::noise (48000, preset + 1);
        auto out = in;
        SingleTest::process (*p, out);
        INFO ("preset " << preset);
        CHECK (SingleTest::maxAbsDiff (in, out) == 0.0f);
        CHECK (p->getLatencySamples() == 0);
    }
}

TEST_CASE ("Throwz : un throw laisse une traîne, finie, dans tous les modes", "[throwz]")
{
    for (int mode = 0; mode < 6; ++mode)
        for (bool reverse : { false, true })
        {
            auto p = make();
            SingleTest::setParam (*p, "mode", (float) mode);
            SingleTest::setParam (*p, "reverse", reverse ? 1.0f : 0.0f);
            SingleTest::setParam (*p, "lowcut", 20.0f);
            SingleTest::setParam (*p, "duck", 0.0f);
            auto out = throwWord (*p);
            INFO ("mode " << mode << " reverse " << reverse);
            REQUIRE (SingleTest::allFinite (out));
            // Après le mot (silence en entrée), il reste un retour audible.
            const float tail = rms (out, (int) (0.6 * sr), (int) (1.0 * sr));
            CHECK (tail > 0.003f);
            CHECK (out.getMagnitude (0, out.getNumSamples()) < 4.0f);
        }
}

TEST_CASE ("Throwz : la traîne s'éteint, puis la sortie redevient sèche exacte", "[throwz]")
{
    auto p = make (0);
    SingleTest::setParam (*p, "length", 0.0f);
    throwWord (*p, 6.0);
    auto in = SingleTest::noise (24000, 3);
    auto out = in;
    SingleTest::process (*p, out);
    CHECK (SingleTest::maxAbsDiff (in, out) == 0.0f);
}

TEST_CASE ("Throwz : KILL coupe la traîne net", "[throwz]")
{
    for (int mode : { 1, 3 })
    {
        auto p = make();
        SingleTest::setParam (*p, "mode", (float) mode);
        SingleTest::setParam (*p, "length", 100.0f);
        throwWord (*p, 1.0);
        SingleTest::setParam (*p, "kill", 1.0f);
        juce::AudioBuffer<float> silence (2, (int) (0.5 * sr));
        silence.clear();
        SingleTest::process (*p, silence);
        SingleTest::setParam (*p, "kill", 0.0f);
        juce::AudioBuffer<float> after (2, (int) (1.0 * sr));
        after.clear();
        SingleTest::process (*p, after);
        INFO ("mode " << mode);
        CHECK (silence.getMagnitude (0, (int) (0.1 * sr), silence.getNumSamples() - (int) (0.1 * sr)) == 0.0f);
        CHECK (after.getMagnitude (0, after.getNumSamples()) == 0.0f);
    }
}

TEST_CASE ("Throwz : HOLD garde la traîne, DRY CUT baisse le sec pendant le throw", "[throwz]")
{
    {
        auto p = make (1);
        SingleTest::setParam (*p, "length", 0.0f);
        throwWord (*p, 0.8);
        SingleTest::setParam (*p, "hold", 1.0f);
        juce::AudioBuffer<float> b (2, (int) (4.0 * sr));
        b.clear();
        SingleTest::process (*p, b);
        CHECK (rms (b, (int) (3.0 * sr), (int) (0.5 * sr)) > 0.3f * rms (b, 0, (int) (0.5 * sr)));
    }
    {
        auto p = make (0);
        SingleTest::setParam (*p, "drycut", 100.0f);
        SingleTest::setParam (*p, "level", -24.0f);
        SingleTest::setParam (*p, "throw", 1.0f);
        auto in = SingleTest::noise ((int) (0.5 * sr), 5);
        auto out = in;
        SingleTest::process (*p, out);
        CHECK (rms (out, (int) (0.2 * sr), (int) (0.2 * sr)) < 0.5f * rms (in, (int) (0.2 * sr), (int) (0.2 * sr)));
    }
}

TEST_CASE ("Throwz : DUCK baisse le retour quand la voix chante", "[throwz]")
{
    float wet[2] {};
    for (int k = 0; k < 2; ++k)
    {
        auto p = make (1);
        SingleTest::setParam (*p, "always", 1.0f);
        SingleTest::setParam (*p, "duck", k == 0 ? 0.0f : 100.0f);
        auto in = SingleTest::noise ((int) sr, 9);
        auto out = in;
        SingleTest::process (*p, out);
        for (int ch = 0; ch < 2; ++ch)
            out.addFrom (ch, 0, in, ch, 0, in.getNumSamples(), -1.0f);
        wet[k] = rms (out, (int) (0.5 * sr), (int) (0.4 * sr));
    }
    CHECK (wet[1] < 0.5f * wet[0]);
}

TEST_CASE ("Throwz : blocs variables, mono, 44,1 et 96 kHz, état sauvé", "[throwz]")
{
    for (double rate : { 44100.0, 96000.0 })
    {
        auto p = make (5, rate, 256);
        juce::AudioBuffer<float> b = SingleTest::noise ((int) rate, 2);
        juce::MidiBuffer midi;
        SingleTest::setParam (*p, "throw", 1.0f);
        int pos = 0;
        for (int n : { 1, 17, 256, 1024, 33, 4096 })
        {
            n = juce::jmin (n, b.getNumSamples() - pos);
            juce::AudioBuffer<float> view (b.getArrayOfWritePointers(), 2, pos, n);
            p->processBlock (view, midi);
            pos += n;
        }
        CHECK (SingleTest::allFinite (b));
    }

    {
        ThrowzProcessor p;
        p.setPlayConfigDetails (1, 1, sr, 512);
        p.prepareToPlay (sr, 512);
        SingleTest::setParam (p, "throw", 1.0f);
        juce::AudioBuffer<float> b (1, 24000);
        for (int i = 0; i < b.getNumSamples(); ++i) b.setSample (0, i, std::sin ((float) i * 0.05f) * 0.3f);
        juce::MidiBuffer midi;
        p.processBlock (b, midi);
        CHECK (SingleTest::allFinite (b));
    }

    auto a = make (3);
    SingleTest::setParam (*a, "length", 77.0f);
    juce::MemoryBlock mb;
    a->getStateInformation (mb);
    auto b = make (0);
    b->setStateInformation (mb.getData(), (int) mb.getSize());
    CHECK (b->getState().getRawParameterValue ("length")->load() == 77.0f);
    CHECK (b->getPresetIndex() == 3);
}

TEST_CASE ("Throwz : l'éditeur s'ouvre et se dessine à toutes les tailles", "[ui]")
{
    auto p = make (5);
    std::unique_ptr<juce::AudioProcessorEditor> editor (p->createEditor());
    REQUIRE (editor != nullptr);
    for (auto scale : { 0.75f, 1.0f, 1.5f })
    {
        editor->setSize (juce::roundToInt (ThrowzEditor::baseW * scale), juce::roundToInt (ThrowzEditor::baseH * scale));
        auto image = editor->createComponentSnapshot (editor->getLocalBounds());
        CHECK (image.getWidth() == editor->getWidth());
    }
    editor->setSize (ThrowzEditor::baseW, ThrowzEditor::baseH);
    if (const auto dir = juce::SystemStats::getEnvironmentVariable ("MIX_SNAPSHOT_DIR", {}); dir.isNotEmpty())
    {
        SingleTest::setParam (*p, "throw", 1.0f);
        auto image = editor->createComponentSnapshot (editor->getLocalBounds(), true, 2.0f);
        juce::File file (juce::File (dir).getChildFile ("Throwz.png"));
        file.deleteFile();
        juce::FileOutputStream out (file);
        juce::PNGImageFormat().writeImageToStream (image, out);
    }
}
