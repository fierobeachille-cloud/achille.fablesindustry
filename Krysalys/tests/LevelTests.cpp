// Niveau de chaque effet pour les lumières de l'interface (brief v10, étape 2) : crête du wet mesurée sur le thread
// audio sans lock, lue et remise à zéro par l'interface, transformée en niveau 0..1 par LevelFollower.

#include "helpers/AudioTestHelpers.h"
#include "PluginEditor.h"

#include <catch2/catch_test_macros.hpp>

using namespace TestAudio;

namespace
{
    EffectModule& moduleOf (ChrysalisProcessor& p, const juce::String& id)
    {
        return *p.getRack().getModules()[(size_t) p.getRack().indexOf (id)];
    }

    // Une seconde de dents de scie (crête 0,5) ; renvoie la crête lue sur le module à la fin.
    float peakAfterPlaying (ChrysalisProcessor& p, const juce::String& id)
    {
        Source saw;
        saw.saw = true;
        Stats s;
        process (p, &saw, blocksFor (1.0), s);
        return moduleOf (p, id).takeOutputPeak();
    }
}

TEST_CASE ("Crête de chaque effet : mesurée allumé, nulle éteint, remise à zéro à la lecture", "[level]")
{
    SECTION ("effet éteint : rien n'est mesuré")
    {
        auto p = makeProcessor();
        CHECK (peakAfterPlaying (*p, "chorus") == 0.0f);
    }

    SECTION ("effet allumé : la crête du wet arrive, puis la lecture la remet à zéro")
    {
        auto p = makeProcessor();
        set (*p, "dist_on", 1.0f);
        const auto peak = peakAfterPlaying (*p, "dist");
        INFO ("crête " << peak);
        CHECK (peak > 0.05f);
        CHECK (peak < 2.0f);
        CHECK (moduleOf (*p, "dist").takeOutputPeak() == 0.0f);
    }

    SECTION ("pondérée par le Mix du module")
    {
        auto full = makeProcessor();
        set (*full, "eq_on", 1.0f);
        set (*full, "eq_mix", 100.0f);
        auto half = makeProcessor();
        set (*half, "eq_on", 1.0f);
        set (*half, "eq_mix", 50.0f);

        const auto ratio = peakAfterPlaying (*half, "eq") / juce::jmax (1.0e-6f, peakAfterPlaying (*full, "eq"));
        INFO ("rapport Mix 50 % / Mix 100 % : " << ratio);
        CHECK (ratio > 0.45f);
        CHECK (ratio < 0.55f);
    }
}

TEST_CASE ("LevelFollower : montée immédiate, retombée en un peu plus d'une demi-seconde", "[level]")
{
    LevelFollower follower;

    // -6 dBFS et plus = 1 ; la première image monte déjà au-delà de la moitié.
    CHECK (follower.push (0.5f, 1.0f / 60.0f) > 0.55f);

    for (int i = 0; i < 10; ++i)
        follower.push (0.5f, 1.0f / 60.0f);

    CHECK (follower.level > 0.99f);

    // Silence : moins de 5 % après 0,6 s.
    for (int i = 0; i < 36; ++i)
        follower.push (0.0f, 1.0f / 60.0f);

    INFO ("niveau après 0,6 s de silence : " << follower.level);
    CHECK (follower.level < 0.05f);

    // -42 dBFS et moins = 0.
    LevelFollower quiet;
    CHECK (quiet.push (juce::Decibels::decibelsToGain (-50.0f), 0.016f) == 0.0f);
}

TEST_CASE ("Éditeur : les niveaux suivent les effets allumés", "[level][ui]")
{
    auto p = makeProcessor();
    loadPreset (*p, "Dark Orchidae");  // chorus, distorsion, EQ allumés ; phaser et halftime éteints
    std::unique_ptr<ChrysalisEditor> editor (dynamic_cast<ChrysalisEditor*> (p->createEditorAndMakeActive()));
    REQUIRE (editor != nullptr);

    Source saw;
    saw.saw = true;
    Stats s;
    process (*p, &saw, blocksFor (0.5), s);
    editor->advanceAnimation (1.0f / 60.0f);

    const auto& rack = p->getRack();
    CHECK (editor->getModuleLevel (rack.indexOf ("chorus")) > 0.2f);
    CHECK (editor->getModuleLevel (rack.indexOf ("dist")) > 0.2f);
    CHECK (editor->getModuleLevel (rack.indexOf ("phaser")) == 0.0f);
    CHECK (editor->getModuleLevel (rack.indexOf ("halftime")) == 0.0f);

    // Plus de son : les lumières retombent.
    for (int frame = 0; frame < 60; ++frame)
        editor->advanceAnimation (1.0f / 60.0f);

    CHECK (editor->getModuleLevel (rack.indexOf ("chorus")) < 0.05f);
}
