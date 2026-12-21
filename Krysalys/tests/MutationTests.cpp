// Mutation (brief v14 §5, concept B) : une génération ne change qu'au plus K pas ; Evolve Off = génome figé ; la même
// mesure recalculée (saut dans le morceau) = même motif ; Mutate 0 % = son direct ; même sortie pour toutes les
// tailles de bloc ; pas de clic ni de NaN ; graine sauvegardée.

#include "helpers/AudioTestHelpers.h"
#include "dsp/modules/Mutation.h"

#include <catch2/catch_test_macros.hpp>

using namespace TestAudio;

namespace
{
    struct Host : juce::AudioPlayHead
    {
        double bpm = 120.0, ppq = 0.0;

        juce::Optional<PositionInfo> getPosition() const override
        {
            PositionInfo info;
            info.setBpm (bpm);
            info.setPpqPosition (ppq);
            info.setIsPlaying (true);
            info.setTimeSignature (juce::AudioPlayHead::TimeSignature { 4, 4 });
            return info;
        }
    };

    // Entrée calée sur la position du morceau (n = échantillon absolu depuis le début) : une note par noire.
    float input (juce::int64 n)
    {
        const double freqs[] { 220.0, 261.63, 329.63, 392.0, 293.66 };
        const auto note = (int) ((n / 24000) % 5);
        const auto phase = std::fmod ((double) n * freqs[note] / defaultRate, 1.0);
        return (float) (0.3 * (2.0 * phase - 1.0));
    }

    std::unique_ptr<ChrysalisProcessor> mutation (int blockSize = defaultBlock, float mutate = 80.0f, int evolve = 1, int gene = 77)
    {
        auto p = makeProcessor (defaultRate, blockSize);
        set (*p, "mutation_on", 1.0f);
        set (*p, "mutation_macro", mutate);
        set (*p, "mutation_evolve", (float) evolve);
        set (*p, "mutation_gene", (float) gene);
        return p;
    }

    // Joue de startBar à endBar (mesures de 4 noires à 120 BPM = 96000 échantillons), latence retirée.
    std::vector<float> play (ChrysalisProcessor& p, int blockSize, double startBar, double endBar)
    {
        Host host;
        host.ppq = startBar * 4.0;
        p.setPlayHead (&host);
        const auto first = (juce::int64) (startBar * 96000.0), last = (juce::int64) (endBar * 96000.0);
        juce::AudioBuffer<float> buffer (2, blockSize);
        juce::MidiBuffer midi;
        std::vector<float> out;

        for (auto n = first; n < last; n += blockSize)
        {
            const auto length = (int) juce::jmin ((juce::int64) blockSize, last - n);
            buffer.setSize (2, length, false, false, true);

            for (int i = 0; i < length; ++i)
                buffer.setSample (0, i, input (n + i)), buffer.setSample (1, i, input (n + i));

            p.processBlock (buffer, midi);
            host.ppq += length / defaultRate * 2.0;

            for (int i = 0; i < length; ++i)
                out.push_back (buffer.getSample (0, i));
        }

        p.setPlayHead (nullptr);
        out.erase (out.begin(), out.begin() + juce::jmin ((std::ptrdiff_t) out.size(), (std::ptrdiff_t) p.getLatencySamples()));
        return out;
    }

    bool transformed (const Mutation::Genome& g, int step, float mutate) { return ! Mutation::stepFor (g, step, mutate).isOriginal(); }
}

TEST_CASE ("Mutation : une génération ne change qu'au plus K pas ; Evolve Off = figé", "[mutation]")
{
    for (const auto changes : { 1, 2 })
        for (juce::uint32 seed = 1; seed < 40; ++seed)
        {
            Mutation::Genome a, b;

            for (juce::int64 g = 0; g < 12; ++g)
            {
                Mutation::buildGenome (seed, changes, g, a);
                Mutation::buildGenome (seed, changes, g + 1, b);
                int differences = 0;

                for (int step = 0; step < 16; ++step)
                {
                    const auto sa = Mutation::stepFor (a, step, 0.6f), sb = Mutation::stepFor (b, step, 0.6f);
                    differences += (sa.kind != sb.kind || sa.glitch != sb.glitch) ? 1 : 0;
                }

                INFO ("graine " << seed << ", génération " << g << ", K = " << changes);
                REQUIRE (differences <= changes);
            }
        }

    // L'évolution existe bien : sur 16 générations, le génome finit par changer.
    Mutation::Genome start, later;
    Mutation::buildGenome (5, 1, 0, start);
    Mutation::buildGenome (5, 1, 16, later);
    int changed = 0;

    for (int step = 0; step < 16; ++step)
        changed += transformed (start, step, 0.6f) != transformed (later, step, 0.6f) ? 1 : 0;

    CHECK (changed > 0);

    // Evolve Off : une seule génération (0), quelle que soit la mesure ; sinon une génération toutes les N mesures.
    CHECK (Mutation::generationAt (37, 0) == 0);
    CHECK (Mutation::generationAt (7, 2) == 3);
    CHECK (Mutation::generationAt (8, 4) == 2);
    CHECK (Mutation::generationAt (-3, 1) == 0);
}

TEST_CASE ("Mutation : la même mesure recalculée après un saut donne le même son", "[mutation]")
{
    // A joue depuis le début ; B démarre directement à la mesure 10 (saut dans la timeline). Aux mesures 12 et 13,
    // le cocon (mesure précédente) est le même et la génération aussi : la sortie doit être identique.
    auto a = mutation();
    const auto full = play (*a, defaultBlock, 0.0, 14.0);
    auto b = mutation();
    const auto jumped = play (*b, defaultBlock, 10.0, 14.0);

    const auto fromA = (size_t) (12 * 96000), fromB = (size_t) (2 * 96000), length = (size_t) (2 * 96000 - 4000);
    float maxDiff = 0.0f, moved = 0.0f;

    for (size_t i = 0; i < length; ++i)
    {
        maxDiff = juce::jmax (maxDiff, std::abs (full[fromA + i] - jumped[fromB + i]));
        moved = juce::jmax (moved, std::abs (full[fromA + i] - input ((juce::int64) (fromA + i))));
    }

    CHECK (moved > 0.05f);       // le cocon est bien transformé (sinon le test ne prouve rien)
    CHECK (maxDiff < 1.0e-5f);
}

TEST_CASE ("Mutation : Mutate 0 % = son direct ; même sortie pour toutes les tailles de bloc", "[mutation]")
{
    auto dry = mutation (defaultBlock, 0.0f);
    const auto out = play (*dry, defaultBlock, 0.0, 4.0);
    float diff = 0.0f;

    for (size_t i = 4800; i < out.size(); ++i)
        diff = juce::jmax (diff, std::abs (out[i] - input ((juce::int64) i)));

    CHECK (diff < 1.0e-5f);

    std::vector<float> reference;

    for (const auto blockSize : { 64, 1, 512, 4096 })
    {
        auto p = mutation (blockSize);
        const auto o = play (*p, blockSize, 0.0, 5.0);

        if (reference.empty())
        {
            reference = o;
            continue;
        }

        REQUIRE (o.size() == reference.size());
        float maxDiff = 0.0f;

        for (size_t i = 0; i < o.size(); ++i)
            maxDiff = juce::jmax (maxDiff, std::abs (o[i] - reference[i]));

        // Avec un hôte, la position (ppq) est redonnée à chaque bloc : son arrondi déplace la lecture interpolée d'une
        // fraction infime (1e-6, -116 dB). Le motif, lui, est identique.
        INFO ("blocs de " << blockSize);
        CHECK (maxDiff < 1.0e-5f);
    }
}

TEST_CASE ("Mutation : sans clic, jamais de NaN, gène sauvegardé", "[mutation][clicks]")
{
    auto p = mutation (defaultBlock, 100.0f, 1, 4242);
    const auto out = play (*p, defaultBlock, 0.0, 8.0);
    float curvature = 0.0f, dryCurvature = 0.0f;

    for (size_t i = 2; i < out.size(); ++i)
    {
        REQUIRE (std::isfinite (out[i]));
        curvature = juce::jmax (curvature, std::abs (out[i] - 2.0f * out[i - 1] + out[i - 2]));
    }

    // Référence : l'entrée en dents de scie a ses propres sauts (fronts de la scie, changements de note).
    for (juce::int64 n = 2; n < (juce::int64) out.size(); ++n)
        dryCurvature = juce::jmax (dryCurvature, std::abs (input (n) - 2.0f * input (n - 1) + input (n - 2)));

    INFO ("courbure " << curvature << " (entrée " << dryCurvature << ")");
    CHECK (curvature <= dryCurvature * 1.5f);

    juce::MemoryBlock state;
    p->getStateInformation (state);
    auto q = makeProcessor();
    q->setStateInformation (state.getData(), (int) state.getSize());
    CHECK (q->apvts.getRawParameterValue ("mutation_gene")->load() == 4242.0f);
    CHECK (q->apvts.getRawParameterValue ("mutation_evolve")->load() == 1.0f);
}

#include "PluginEditor.h"

TEST_CASE ("Mutation : panneau sous la fleur, toujours affiché, allumé / éteint en un clic, GENE, captures", "[mutation][ui]")
{
    auto p = mutation (defaultBlock, 70.0f, 1, 77);
    const auto index = p->getRack().indexOf ("mutation");

    // Effet vedette : toujours « affiché » (jamais coupé parce que masqué), même si on essaie de le masquer.
    p->setModuleVisible (index, false);
    CHECK (p->getVisibleModules()[(size_t) index]);
    CHECK (p->apvts.getRawParameterValue ("mutation_on")->load() >= 0.5f);

    play (*p, defaultBlock, 0.0, 3.3);  // 3 générations (Evolve 1 mesure), un pas en cours

    std::unique_ptr<ChrysalisEditor> editor (dynamic_cast<ChrysalisEditor*> (p->createEditorAndMakeActive()));
    REQUIRE (editor != nullptr);
    const auto before = editor->getUiScale();
    editor->setUiScale (1.0f);

    auto* dock = editor->getMutationDockForTest();
    REQUIRE (dock != nullptr);
    CHECK (dock->isVisible());
    CHECK (dock->getWidth() > 400);
    CHECK_FALSE (editor->getStripForTest (index).isShowing());  // pas de bande dans la colonne des effets

    // Un clic : éteint ; un autre : rallumé.
    dock->getPowerButton().triggerClick();
    juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
    CHECK (p->apvts.getRawParameterValue ("mutation_on")->load() < 0.5f);
    CHECK_FALSE (dock->getHelix().isEnabled());
    dock->getPowerButton().triggerClick();
    juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
    CHECK (p->apvts.getRawParameterValue ("mutation_on")->load() >= 0.5f);
    CHECK (dock->getHelix().isEnabled());

    // Le dé ne touche pas à Mutation.
    for (int r = 0; r < 10; ++r)
        p->randomize (ChrysalisProcessor::DiceMode::allFx);

    CHECK (p->apvts.getRawParameterValue ("mutation_on")->load() >= 0.5f);

    for (int f = 0; f < 20; ++f)
        dock->tick (0.6f, 1.0f / 30.0f);

    // Clic sur l'orbe GENE : nouvelle graine.
    auto& helix = dock->getHelix();
    const auto seed = p->apvts.getRawParameterValue ("mutation_gene")->load();
    const auto orb = juce::Point<float> ((float) helix.getWidth() - (float) helix.getHeight() * 0.5f, (float) helix.getHeight() * 0.5f);
    helix.mouseUp (juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), orb, {}, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f,
                                     &helix, &helix, juce::Time::getCurrentTime(), orb, juce::Time::getCurrentTime(), 1, false));
    CHECK (p->apvts.getRawParameterValue ("mutation_gene")->load() != seed);

    for (int f = 0; f < 60; ++f)
        dock->tick (0.6f, 1.0f / 30.0f);

    auto snap = [&] (const juce::String& name, juce::Component& c, float scale)
    {
        const auto file = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("chrysalis-ui/" + name + ".png");
        file.getParentDirectory().createDirectory();
        file.deleteFile();
        juce::FileOutputStream out (file);
        REQUIRE (juce::PNGImageFormat().writeImageToStream (c.createComponentSnapshot (c.getLocalBounds(), true, scale), out));
    };

    snap ("mutation-panneau-200", *dock, 2.0f);
    snap ("mutation-ecran-100", *editor, 1.0f);
    editor->setAdvanced (true);
    snap ("mutation-advanced-100", *editor, 1.0f);
    editor->setAdvanced (false);

    editor->setUiScale (before);
    p->editorBeingDeleted (editor.get());
}
