// Coût de l'interface, mesuré sans fenêtre (rendu logiciel dans une image) : sert à comparer avant / après.
// Le chiffre réel dans un hôte (Direct2D) se mesure à part sur l'application standalone (voir benchmarks/README).
//   Benchmarks.exe "[ui]"

#include "PluginEditor.h"

#include <catch2/catch_test_macros.hpp>

#include <map>

namespace
{
    constexpr double rate = 48000.0;
    constexpr int blockSize = 256;

    // Temps moyen (ms) de « frames » appels de work().
    double averageMs (int frames, const std::function<void()>& work)
    {
        for (int i = 0; i < 10; ++i)
            work();

        const auto start = juce::Time::getHighResolutionTicks();

        for (int i = 0; i < frames; ++i)
            work();

        return 1000.0 * juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - start) / frames;
    }

    // Dessine un composant dans une image logicielle gardée d'un appel à l'autre : mesure le dessin seul
    // (createComponentSnapshot crée une image native à chaque appel, plus chère que le dessin d'un petit contrôle).
    void paintInto (juce::Component& c)
    {
        static std::map<juce::Component*, juce::Image> images;
        auto& image = images[&c];

        if (image.getWidth() != c.getWidth() || image.getHeight() != c.getHeight())
            image = juce::Image (juce::Image::ARGB, juce::jmax (1, c.getWidth()), juce::jmax (1, c.getHeight()), true, juce::SoftwareImageType());

        image.clear (image.getBounds());
        juce::Graphics g (image);
        c.paintEntireComponent (g, true);
    }

    void feedAudio (ChrysalisProcessor& p, int blocks)
    {
        juce::AudioBuffer<float> buffer (2, blockSize);
        juce::MidiBuffer midi;
        static double phase = 0.0;

        for (int b = 0; b < blocks; ++b)
        {
            for (int i = 0; i < blockSize; ++i)
            {
                phase += 220.0 / rate;
                phase -= std::floor (phase);
                buffer.setSample (0, i, (float) (0.3 * (2.0 * phase - 1.0)));
                buffer.setSample (1, i, (float) (0.25 * (2.0 * phase - 1.0)));
            }

            p.processBlock (buffer, midi);
        }
    }
}

TEST_CASE ("Coût de l'interface (rendu logiciel, sans fenêtre)", "[ui]")
{
    ChrysalisProcessor p;
    p.setRateAndBufferSizeDetails (rate, blockSize);
    p.prepareToPlay (rate, blockSize);

    for (int i = 0; i < p.getPresets().getNumPresets(); ++i)
        if (p.getPresets().getName (i) == "Midnight Bloom")
            p.getPresets().load (i);

    auto* editor = dynamic_cast<ChrysalisEditor*> (p.createEditorAndMakeActive());
    REQUIRE (editor != nullptr);
    editor->setFlowerHidden (false, false);

    auto& flower = editor->getFlowerComponent();

    // Fables : une image à 30 images/s (animation + dessin de la zone de la fleur).
    const auto flowerMs = averageMs (120, [&]
    {
        feedAudio (p, 6);
        editor->advanceAnimation (1.0f / 30.0f);
        flower.createComponentSnapshot (flower.getLocalBounds(), true, 1.0f);
    });

    // Lumières des bandes (brief v10) : pire cas, chaque contrôle lumineux de chaque bande allumée est repeint à
    // chaque image (en vrai, seuls ceux dont la lumière bouge de plus de 1 % le sont).
    std::vector<EffectStrip*> strips;
    std::function<void (juce::Component&)> collect = [&] (juce::Component& c)
    {
        if (auto* strip = dynamic_cast<EffectStrip*> (&c))
            strips.push_back (strip);

        for (auto* child : c.getChildren())
            collect (*child);
    };
    collect (*editor);

    float phase = 0.0f;
    const auto lightsMs = averageMs (120, [&]
    {
        phase += 0.37f;
        const auto level = 0.5f + 0.5f * std::sin (phase);

        for (auto* strip : strips)
        {
            strip->tick (level, 1.0f / 60.0f);

            for (auto* child : strip->getChildren())
                if (dynamic_cast<juce::Slider*> (child) != nullptr || dynamic_cast<TubeSelector*> (child) != nullptr
                    || dynamic_cast<SightButton*> (child) != nullptr)
                    paintInto (*child);
        }
    });

    // Détail par type de contrôle (une bande).
    if (! strips.empty())
    {
        auto timeOf = [&] (auto predicate)
        {
            return averageMs (120, [&]
            {
                for (auto* child : strips.front()->getChildren())
                    if (predicate (child))
                        paintInto (*child);
            });
        };

        const auto knobMs = timeOf ([] (juce::Component* c) { return dynamic_cast<juce::Slider*> (c) != nullptr; });
        const auto chipsMs = timeOf ([] (juce::Component* c) { return dynamic_cast<TubeSelector*> (c) != nullptr; });
        const auto sightMs = timeOf ([] (juce::Component* c) { return dynamic_cast<SightButton*> (c) != nullptr; });
        WARN ("Une bande : knob " << juce::String (knobMs, 3).toStdString() << " ms, modes " << juce::String (chipsMs, 3).toStdString()
              << " ms, viseur " << juce::String (sightMs, 3).toStdString() << " ms");
    }

    // Knobs globaux (Dry / Wet, Output) : les plus grands knobs, repeints quand la lumière bouge.
    {
        std::vector<juce::Slider*> globals;

        for (auto* child : editor->getChildren())
            if (auto* slider = dynamic_cast<juce::Slider*> (child); slider != nullptr && slider->getParentComponent() == editor)
                globals.push_back (slider);

        const auto globalMs = averageMs (120, [&] { for (auto* knob : globals) paintInto (*knob); });
        WARN ("Knobs globaux (" << globals.size() << ") : " << juce::String (globalMs, 3).toStdString() << " ms par rafraîchissement -> "
              << juce::String (globalMs * 30.0 / 10.0, 1).toStdString() << " % d'un cœur à 30 Hz");
    }

    // Fenêtre entière redessinée (pire cas : tout est invalidé).
    const auto fullMs = averageMs (30, [&] { editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f); });

    // Réglages avancés (v12 §3 : avant / après la vue en colonnes) : fenêtre entière, puis lumières des panneaux.
    editor->setAdvanced (true);
    editor->advanceAnimation (0.1f);
    const auto advancedFullMs = averageMs (30, [&] { editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f); });
    const auto advancedFrameMs = averageMs (60, [&]
    {
        feedAudio (p, 6);
        editor->advanceAnimation (1.0f / 30.0f);
    });
    WARN ("Advanced : fenêtre entière " << juce::String (advancedFullMs, 2).toStdString() << " ms ; une image (animation, sans dessin) "
          << juce::String (advancedFrameMs, 2).toStdString() << " ms");
    editor->setAdvanced (false);

    editor->setFlowerHidden (true, false);
    const auto hiddenFullMs = averageMs (30, [&] { editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f); });

    {
        const char* names[] { "pixels", "post", "blobs", "blit", "construction", "tracking", "coeur", "hud" };
        juce::String stages;

        if (auto* view = dynamic_cast<FlowerView*> (&flower))
            for (int k = 0; k < FlowerView::numStages; ++k)
                stages << names[k] << " " << juce::String (view->getStageMs()[(size_t) k], 2) << " ms  ";

        WARN ("Fables, étapes : " << stages.toStdString() << " (dernier rendu " << juce::String (dynamic_cast<FlowerView*> (&flower) != nullptr ? dynamic_cast<FlowerView*> (&flower)->getLastRenderMs() : 0.0f, 2).toStdString() << " ms)");
    }

    WARN ("Fables, une image : " << juce::String (flowerMs, 2).toStdString() << " ms -> "
          << juce::String (flowerMs * 30.0 / 10.0, 1).toStdString() << " % d'un cœur à 30 images/s");
    WARN ("Lumières des bandes (" << strips.size() << " bandes, pire cas) : " << juce::String (lightsMs, 2).toStdString() << " ms par rafraîchissement -> "
          << juce::String (lightsMs * 30.0 / 10.0, 1).toStdString() << " % d'un cœur à 30 Hz (cadence des lumières)");
    WARN ("Fenêtre entière : " << juce::String (fullMs, 2).toStdString() << " ms (Fables affichée), "
          << juce::String (hiddenFullMs, 2).toStdString() << " ms (Fables masquée)");

    p.editorBeingDeleted (editor);
    delete editor;
}
