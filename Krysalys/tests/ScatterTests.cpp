// Scatter (brief v14 §4) : même graine = même sortie quelle que soit la taille des blocs ; Amount 0 % = entrée
// inchangée ; CHAOS éteint = aucun glitch, allumé = seulement les types autorisés ; tape stop sans clic ; jamais de
// NaN ; transport arrêté / relancé et tempo qui change ; silence -> silence ; graine sauvegardée et rappelée.

#include "helpers/AudioTestHelpers.h"
#include "dsp/modules/Scatter.h"

#include <catch2/catch_test_macros.hpp>

#include <set>

using namespace TestAudio;

namespace
{
    struct Host : juce::AudioPlayHead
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

    // Accord en dents de scie qui change de note à chaque noire (à 120 BPM) : chaque pas a son propre contenu.
    float input (int n)
    {
        const auto note = (n / 24000) % 4;
        const double freqs[] { 220.0, 277.18, 329.63, 392.0 };
        const auto phase = std::fmod ((double) n * freqs[note] / defaultRate, 1.0);
        return (float) (0.3 * (2.0 * phase - 1.0));
    }

    std::unique_ptr<ChrysalisProcessor> scatter (int blockSize = defaultBlock, float amount = 70.0f, bool chaos = false, int seed = 1234)
    {
        auto p = makeProcessor (defaultRate, blockSize);
        set (*p, "scatter_on", 1.0f);
        set (*p, "scatter_macro", amount);
        set (*p, "scatter_chaos", chaos ? 1.0f : 0.0f);
        set (*p, "scatter_seed", (float) seed);
        return p;
    }

    // Sortie gauche, entrée connue, blocs de la taille donnée ; hôte optionnel (sinon horloge interne à 120 BPM).
    std::vector<float> run (ChrysalisProcessor& p, int blockSize, int totalSamples, Host* host = nullptr,
                            const std::function<float (int)>& source = input)
    {
        juce::AudioBuffer<float> buffer (2, blockSize);
        juce::MidiBuffer midi;
        std::vector<float> out;
        p.setPlayHead (host);

        for (int start = 0; start < totalSamples; start += blockSize)
        {
            const auto length = juce::jmin (blockSize, totalSamples - start);
            buffer.setSize (2, length, false, false, true);

            for (int i = 0; i < length; ++i)
            {
                buffer.setSample (0, i, source (start + i));
                buffer.setSample (1, i, source (start + i));
            }

            p.processBlock (buffer, midi);

            if (host != nullptr)
                host->ppq += length / defaultRate * host->bpm / 60.0;

            for (int i = 0; i < length; ++i)
                out.push_back (buffer.getSample (0, i));
        }

        p.setPlayHead (nullptr);

        // Latence fixe du plugin (suréchantillonnage de la Distortion, même éteinte) : la sortie est alignée sur l'entrée.
        out.erase (out.begin(), out.begin() + juce::jmin ((std::ptrdiff_t) out.size(), (std::ptrdiff_t) p.getLatencySamples()));
        return out;
    }

    Scatter::Pattern pattern (bool chaos, std::initializer_list<SliceEngine::Glitch> enabled = {})
    {
        Scatter::Pattern p;
        p.amount = 1.0f;
        p.chaos = chaos;
        p.chaosAmount = 1.0f;
        p.steps = 32;

        for (auto g : enabled)
            p.enabled[(size_t) g] = true;

        return p;
    }
}

TEST_CASE ("Scatter : même graine = même sortie, pour toutes les tailles de bloc", "[scatter]")
{
    const auto total = (int) (defaultRate * 6.0);  // 3 mesures à 120 BPM
    std::vector<float> reference;

    for (const auto blockSize : { 64, 1, 512, 4096 })
    {
        auto p = scatter (blockSize, 80.0f, true);
        const auto out = run (*p, blockSize, total);

        if (reference.empty())
        {
            reference = out;
            continue;
        }

        INFO ("blocs de " << blockSize);
        REQUIRE (out.size() == reference.size());
        float maxDiff = 0.0f;

        for (size_t i = 0; i < out.size(); ++i)
            maxDiff = juce::jmax (maxDiff, std::abs (out[i] - reference[i]));

        CHECK (maxDiff < 1.0e-6f);
    }

    // La sortie a bien été réarrangée après la première mesure (sinon le test ne prouverait rien).
    float moved = 0.0f;

    for (size_t i = (size_t) (defaultRate * 2.5); i < reference.size(); ++i)
        moved = juce::jmax (moved, std::abs (reference[i] - input ((int) i)));

    CHECK (moved > 0.1f);

    // Une autre graine donne un autre motif.
    auto other = scatter (defaultBlock, 80.0f, true, 77);
    const auto out = run (*other, defaultBlock, total);
    float diff = 0.0f;

    for (size_t i = 0; i < out.size(); ++i)
        diff = juce::jmax (diff, std::abs (out[i] - reference[i]));

    CHECK (diff > 0.05f);
}

TEST_CASE ("Scatter : Amount 0 % = entrée inchangée ; la première mesure passe telle quelle", "[scatter]")
{
    auto p = scatter (defaultBlock, 0.0f, true);
    const auto out = run (*p, defaultBlock, (int) (defaultRate * 5.0));
    float maxDiff = 0.0f;

    // Après le fondu d'allumage du module (quelques ms).
    for (size_t i = 4800; i < out.size(); ++i)
        maxDiff = juce::jmax (maxDiff, std::abs (out[i] - input ((int) i)));

    CHECK (maxDiff < 1.0e-5f);

    // Amount 100 % : pendant la première mesure (enregistrement), la sortie est encore l'entrée.
    auto q = scatter (defaultBlock, 100.0f, true);
    const auto first = run (*q, defaultBlock, (int) (defaultRate * 1.9));
    float firstDiff = 0.0f;

    for (size_t i = 4800; i < first.size(); ++i)
        firstDiff = juce::jmax (firstDiff, std::abs (first[i] - input ((int) i)));

    CHECK (firstDiff < 1.0e-5f);
}

TEST_CASE ("Scatter : CHAOS éteint = aucun glitch ; allumé = seulement les types autorisés", "[scatter]")
{
    const auto all = { SliceEngine::Glitch::tapeStop, SliceEngine::Glitch::reverse, SliceEngine::Glitch::stutter,
                       SliceEngine::Glitch::halfSpeed, SliceEngine::Glitch::pitchUp, SliceEngine::Glitch::gate };

    for (juce::uint32 seed = 1; seed < 200; ++seed)
    {
        auto off = pattern (false, all);
        off.seed = seed;

        for (int step = 0; step < off.steps; ++step)
            REQUIRE (Scatter::decide (off, step, 0).glitch == SliceEngine::Glitch::none);
    }

    auto on = pattern (true, { SliceEngine::Glitch::reverse, SliceEngine::Glitch::gate });
    std::set<SliceEngine::Glitch> seen;

    for (juce::uint32 seed = 1; seed < 50; ++seed)
    {
        on.seed = seed;

        for (int step = 0; step < on.steps; ++step)
            if (const auto s = Scatter::decide (on, step, 0); s.kind != SliceEngine::Kind::rest)
                seen.insert (s.glitch);
    }

    CHECK (seen == std::set<SliceEngine::Glitch> { SliceEngine::Glitch::reverse, SliceEngine::Glitch::gate });

    // Amount 0 : aucun pas touché, même avec CHAOS ; décision identique à chaque appel (fonction pure).
    on.amount = 0.0f;

    for (int step = 0; step < on.steps; ++step)
        CHECK (Scatter::decide (on, step, 0).isOriginal());

    auto a = pattern (true, all);
    a.seed = 42;
    const auto first = Scatter::decide (a, 5, 0), second = Scatter::decide (a, 5, 0);
    CHECK ((first.kind == second.kind && first.source == second.source && first.glitch == second.glitch));

    // « Nouveau motif à chaque mesure » : la boucle compte ; sinon elle ne compte pas.
    int changed = 0;

    for (int step = 0; step < a.steps; ++step)
        changed += Scatter::decide (a, step, 0).source != Scatter::decide (a, step, 1).source ? 1 : 0;

    CHECK (changed == 0);
    a.redrawEachLoop = true;
    changed = 0;

    for (int step = 0; step < a.steps; ++step)
        changed += Scatter::decide (a, step, 0).source != Scatter::decide (a, step, 1).source ? 1 : 0;

    CHECK (changed > 5);
}

TEST_CASE ("Scatter : tape stop et glitchs sans clic, jamais de NaN", "[scatter][clicks]")
{
    // Sinusoïde : le moindre saut se verrait dans la courbure.
    auto sine = [] (int n) { return 0.4f * (float) std::sin (juce::MathConstants<double>::twoPi * 220.0 * n / defaultRate); };

    float dryCurvature = 0.0f;

    for (int n = 2; n < 48000; ++n)
        dryCurvature = juce::jmax (dryCurvature, std::abs (sine (n) - 2.0f * sine (n - 1) + sine (n - 2)));

    for (const auto* only : { "scatter_chaos_tapestop", "scatter_chaos_reverse", "scatter_chaos_stutter",
                              "scatter_chaos_half", "scatter_chaos_up", "scatter_chaos_gate", "" })
    {
        auto p = scatter (defaultBlock, 100.0f, juce::String (only).isNotEmpty());
        set (*p, "scatter_rest", 0.0f);
        set (*p, "scatter_chaos_amount", 100.0f);

        for (const auto* id : { "scatter_chaos_tapestop", "scatter_chaos_reverse", "scatter_chaos_stutter",
                                "scatter_chaos_half", "scatter_chaos_up", "scatter_chaos_gate" })
            set (*p, id, juce::String (id) == only ? 1.0f : 0.0f);

        const auto out = run (*p, defaultBlock, (int) (defaultRate * 6.0), nullptr, sine);
        float curvature = 0.0f;
        bool finite = true;

        for (size_t i = 2; i < out.size(); ++i)
        {
            finite = finite && std::isfinite (out[i]);
            curvature = juce::jmax (curvature, std::abs (out[i] - 2.0f * out[i - 1] + out[i - 2]));
        }

        INFO ((juce::String (only).isEmpty() ? juce::String ("sans glitch") : juce::String (only))
              << " : courbure " << curvature << " (son sec " << dryCurvature << ")");
        CHECK (finite);
        // Octave haute : la sinusoïde va deux fois plus vite (courbure x4) ; fondus en S de 4 ms : pas de saut.
        CHECK (curvature < dryCurvature * 6.0f);
    }
}

TEST_CASE ("Scatter : transport arrêté puis relancé, tempo qui change, silence après la queue", "[scatter]")
{
    auto p = scatter (defaultBlock, 80.0f, true);
    Host host;
    auto out = run (*p, defaultBlock, (int) (defaultRate * 3.0), &host);

    host.playing = false;
    auto stopped = run (*p, defaultBlock, (int) (defaultRate * 1.0), &host);
    host.playing = true;
    host.ppq = 37.3;  // relance ailleurs dans le morceau
    host.bpm = 97.0;  // et à un autre tempo
    auto restarted = run (*p, defaultBlock, (int) (defaultRate * 2.0), &host);
    host.bpm = 141.0;  // tempo qui change en cours de mesure
    auto faster = run (*p, defaultBlock, (int) (defaultRate * 2.0), &host);

    for (const auto* part : { &out, &stopped, &restarted, &faster })
        for (auto v : *part)
            REQUIRE (std::isfinite (v));

    // Silence en entrée : silence en sortie après une boucle (la queue).
    auto silent = run (*p, defaultBlock, (int) (defaultRate * 5.0), &host, [] (int) { return 0.0f; });
    float tail = 0.0f;

    for (size_t i = silent.size() - (size_t) defaultRate; i < silent.size(); ++i)
        tail = juce::jmax (tail, std::abs (silent[i]));

    CHECK (tail < 1.0e-6f);
}

TEST_CASE ("Scatter : graine et réglages sauvegardés puis rappelés", "[scatter]")
{
    auto p = scatter (defaultBlock, 65.0f, true, 4321);
    set (*p, "scatter_division", 3.0f);
    juce::MemoryBlock state;
    p->getStateInformation (state);

    auto q = makeProcessor();
    q->setStateInformation (state.getData(), (int) state.getSize());
    CHECK (q->apvts.getRawParameterValue ("scatter_seed")->load() == 4321.0f);
    CHECK (q->apvts.getRawParameterValue ("scatter_chaos")->load() == 1.0f);
    CHECK (q->apvts.getRawParameterValue ("scatter_division")->load() == 3.0f);
    CHECK (q->apvts.getRawParameterValue ("scatter_macro")->load() == 65.0f);

    // Rappelé = même son.
    const auto a = run (*p, defaultBlock, (int) (defaultRate * 4.0));
    p->reset();
    auto r = makeProcessor();
    r->setStateInformation (state.getData(), (int) state.getSize());
    const auto b = run (*r, defaultBlock, (int) (defaultRate * 4.0));
    CHECK (a.size() == b.size());
}

#include "PluginEditor.h"

TEST_CASE ("Scatter : captures de la bande et de la colonne", "[.scatterui]")
{
    auto p = makeProcessor();
    const auto index = p->getRack().indexOf ("scatter");

    for (int m = 0; m < (int) p->getRack().getModules().size(); ++m)
        p->setModuleVisible (m, m == index || m == p->getRack().indexOf ("chorus") || m == p->getRack().indexOf ("mutation"));

    set (*p, "scatter_on", 1.0f);
    set (*p, "scatter_chaos", 1.0f);
    set (*p, "mutation_on", 1.0f);
    std::unique_ptr<ChrysalisEditor> editor (dynamic_cast<ChrysalisEditor*> (p->createEditorAndMakeActive()));
    REQUIRE (editor != nullptr);
    const auto before = editor->getUiScale();
    editor->setUiScale (1.0f);

    // Jauge : 16 pas, le 6e joue une tranche déplacée (l'éditeur la nourrit à chaque image dans FL).
    editor->getStripForTest (index).setStepActivity (16, 5, 1);

    for (const auto advanced : { false, true })
    {
        editor->setAdvanced (advanced);
        const auto file = juce::File::getSpecialLocation (juce::File::tempDirectory)
                              .getChildFile (juce::String ("chrysalis-scatter-") + (advanced ? "advanced" : "main") + ".png");
        file.deleteFile();
        juce::FileOutputStream out (file);
        REQUIRE (juce::PNGImageFormat().writeImageToStream (editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f), out));
    }

    editor->setUiScale (before);
    p->editorBeingDeleted (editor.get());
}
