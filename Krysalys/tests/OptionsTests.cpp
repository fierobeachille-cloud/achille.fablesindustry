// Q8 : options (Output match, limiteur de sécurité, écoute en mono, Eco) : effet mesuré, éteintes = son identique,
// jamais dans les presets.

#include "helpers/AudioTestHelpers.h"
#include "PluginEditor.h"

#include <catch2/catch_test_macros.hpp>

using namespace TestAudio;

namespace
{
    // Sortie (gauche, droite) d'un accord après 2 s ; niveau RMS de l'entrée et de la sortie (dB).
    struct Run
    {
        std::vector<float> left, right;
        double inDb = 0.0, outDb = 0.0;
        float peak = 0.0f;
    };

    Run run (ChrysalisProcessor& p, float inputGain = 1.0f, double seconds = 3.0)
    {
        juce::AudioBuffer<float> buffer (2, defaultBlock);
        juce::MidiBuffer midi;
        Source saw;
        saw.saw = true;
        Run r;
        double in = 0.0, out = 0.0;
        int counted = 0;

        for (int b = 0; b < blocksFor (seconds); ++b)
        {
            saw.fill (buffer, defaultBlock);
            buffer.applyGain (inputGain);
            const auto measure = b >= blocksFor (seconds - 1.0);

            if (measure)
                for (int i = 0; i < defaultBlock; ++i)
                    in += (double) buffer.getSample (0, i) * buffer.getSample (0, i);

            p.processBlock (buffer, midi);

            if (measure)
                for (int i = 0; i < defaultBlock; ++i)
                {
                    out += (double) buffer.getSample (0, i) * buffer.getSample (0, i);
                    r.left.push_back (buffer.getSample (0, i));
                    r.right.push_back (buffer.getSample (1, i));
                    r.peak = juce::jmax (r.peak, std::abs (buffer.getSample (0, i)), std::abs (buffer.getSample (1, i)));
                    ++counted;
                }
        }

        r.inDb = 10.0 * std::log10 (in / counted + 1.0e-30);
        r.outDb = 10.0 * std::log10 (out / counted + 1.0e-30);
        return r;
    }
}

TEST_CASE ("Options éteintes : son identique ; jamais dans un preset ni marquées « modifié »", "[options]")
{
    auto a = makeProcessor();
    auto b = makeProcessor();

    for (auto* p : { a.get(), b.get() })
        loadPreset (*p, "Midnight Bloom");

    CHECK (run (*a).left == run (*b).left);

    for (auto id : { ParamIDs::optionMatch, ParamIDs::optionLimiter, ParamIDs::optionMono, ParamIDs::optionEco })
    {
        INFO (id);
        CHECK (PresetManager::isGlobal (id));
        CHECK (a->apvts.getRawParameterValue (id)->load() == 0.0f);
        set (*a, id, 1.0f);
        CHECK_FALSE (a->getPresets().isModified());
        set (*a, id, 0.0f);
    }
}

TEST_CASE ("Limiteur de sécurité : plus rien au-dessus de 0 dBFS, rien de touché sous -1 dBFS", "[options]")
{
    auto p = makeProcessor();
    set (*p, ParamIDs::outputGain, 12.0f);
    set (*p, ParamIDs::optionLimiter, 1.0f);
    const auto loud = run (*p);
    INFO ("crête " << loud.peak);
    CHECK (loud.peak <= 1.0f);

    auto q = makeProcessor();
    set (*q, ParamIDs::optionLimiter, 1.0f);
    auto plain = makeProcessor();
    CHECK (run (*q, 0.5f).left == run (*plain, 0.5f).left);  // accord à -6 dB : intact
}

TEST_CASE ("Output match : un EQ qui monte de 6 dB revient au niveau de l'entrée", "[options]")
{
    auto boosted = [] (bool match)
    {
        auto p = makeProcessor();
        set (*p, "eq_on", 1.0f);
        set (*p, ParamIDs::outputGain, 6.0f);  // Output n'est pas compensé : il reste le réglage final
        set (*p, ParamIDs::optionMatch, match ? 1.0f : 0.0f);
        set (*p, "eq_low", 12.0f);
        set (*p, "eq_lowfreq", 400.0f);
        return run (*p, 1.0f, 5.0);
    };

    const auto off = boosted (false), on = boosted (true);
    INFO ("sans : " << off.outDb - off.inDb << " dB ; avec : " << on.outDb - on.inDb << " dB");
    CHECK (std::abs ((on.outDb - on.inDb) - 6.0) < 1.0);   // seul Output (+6) reste
    CHECK (std::abs (off.outDb - on.outDb) > 0.5);
}

TEST_CASE ("Écoute en mono : gauche = droite ; Eco : la Distortion reste propre et au même niveau", "[options]")
{
    auto p = makeProcessor();
    loadPreset (*p, "Echo Lily");  // ping-pong : gauche et droite différents
    set (*p, ParamIDs::optionMono, 1.0f);
    const auto mono = run (*p);
    CHECK (mono.left == mono.right);

    auto full = makeProcessor();
    auto eco = makeProcessor();

    for (auto* q : { full.get(), eco.get() })
        loadPreset (*q, "Dark Orchidae");

    set (*eco, ParamIDs::optionEco, 1.0f);
    const auto a = run (*full), b = run (*eco);
    INFO ("niveau normal " << a.outDb << " dB, Eco " << b.outDb << " dB");
    CHECK (std::abs (a.outDb - b.outDb) < 0.5);
    CHECK (b.peak < 2.0f);
}

TEST_CASE ("Menu des options : chaque ligne bascule son réglage", "[options][ui]")
{
    auto p = makeProcessor();
    std::unique_ptr<ChrysalisEditor> editor (dynamic_cast<ChrysalisEditor*> (p->createEditorAndMakeActive()));
    REQUIRE (editor != nullptr);
    editor->toggleOption (2);
    CHECK (p->apvts.getRawParameterValue (ParamIDs::optionLimiter)->load() == 1.0f);
    editor->toggleOption (2);
    CHECK (p->apvts.getRawParameterValue (ParamIDs::optionLimiter)->load() == 0.0f);
    p->editorBeingDeleted (editor.get());
}
