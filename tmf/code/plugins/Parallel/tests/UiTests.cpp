#include <catch2/catch_test_macros.hpp>

#include "PluginEditor.h"

// Fenêtre « Colonnes » : s'ouvre, se dessine de 75 à 150 %, se ferme. MIX_SNAPSHOT_DIR posé = capture PNG.
TEST_CASE ("Interface : l'éditeur s'ouvre, se dessine à toutes les tailles et se ferme", "[ui]")
{
    ParallelProcessor processor;
    processor.setCurrentProgram (2);
    std::unique_ptr<juce::AudioProcessorEditor> editor (processor.createEditor());
    REQUIRE (editor != nullptr);
    CHECK (editor->getWidth() == ParallelEditor::baseWidth);
    CHECK (editor->getHeight() == ParallelEditor::baseHeight);

    for (auto scale : { 0.75f, 1.0f, 1.5f })
    {
        editor->setSize (juce::roundToInt (ParallelEditor::baseWidth * scale), juce::roundToInt (ParallelEditor::baseHeight * scale));
        auto image = editor->createComponentSnapshot (editor->getLocalBounds());
        CHECK (image.getWidth() == editor->getWidth());
    }

    editor->setSize (ParallelEditor::baseWidth, ParallelEditor::baseHeight);
    if (const auto dir = juce::SystemStats::getEnvironmentVariable ("MIX_SNAPSHOT_DIR", {}); dir.isNotEmpty())
    {
        auto image = editor->createComponentSnapshot (editor->getLocalBounds(), true, 2.0f);
        juce::File file (juce::File (dir).getChildFile ("Parallel.png"));
        file.deleteFile();
        juce::FileOutputStream out (file);
        juce::PNGImageFormat().writeImageToStream (image, out);
    }
}
