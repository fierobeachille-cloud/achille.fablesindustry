#include "helpers/AudioTestHelpers.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

using namespace TestAudio;

TEST_CASE ("Instance du plugin", "[basics]")
{
    ChrysalisProcessor plugin;

    SECTION ("nom affiché dans le DAW")
    {
        CHECK_THAT (plugin.getName().toStdString(), Catch::Matchers::Equals ("Chrysalis"));
    }

    SECTION ("le programme a un nom (le validateur VST3 refuse les programmes sans nom)")
    {
        CHECK (plugin.getProgramName (0).isNotEmpty());
    }
}

TEST_CASE ("L'éditeur s'ouvre et se ferme", "[basics]")
{
    auto plugin = makeProcessor();
    auto* editor = plugin->createEditorAndMakeActive();
    REQUIRE (editor != nullptr);
    CHECK (editor->getWidth() > 0);
    plugin->editorBeingDeleted (editor);
    delete editor;
}

TEST_CASE ("La latence déclarée suit celle du rack", "[basics]")
{
    auto plugin = makeProcessor();
    CHECK (plugin->getLatencySamples() == plugin->getRack().getLatencySamples());
}

TEST_CASE ("L'état complet est restauré à l'identique", "[basics][state]")
{
    auto original = makeProcessor();
    loadPreset (*original, "Midnight Bloom");

    // Quelques réglages au hasard par-dessus le preset, et un ordre de chaîne modifié.
    juce::Random random (42);

    for (auto* parameter : original->getParameters())
        if (random.nextFloat() < 0.3f)
            parameter->setValueNotifyingHost (random.nextFloat());

    original->moveModule (original->getRack().indexOf ("phaser"), 1);

    juce::MemoryBlock saved;
    original->getStateInformation (saved);

    auto restored = makeProcessor();
    restored->setStateInformation (saved.getData(), (int) saved.getSize());

    const auto& a = original->getParameters();
    const auto& b = restored->getParameters();
    REQUIRE (a.size() == b.size());

    // On compare les valeurs réelles (un On/Off vaut 0 ou 1, un choix un index), pas la position brute
    // du curseur que le test a posée au hasard.
    for (int i = 0; i < a.size(); ++i)
    {
        auto* ra = dynamic_cast<juce::RangedAudioParameter*> (a[i]);
        auto* rb = dynamic_cast<juce::RangedAudioParameter*> (b[i]);
        REQUIRE (ra != nullptr);
        REQUIRE (rb != nullptr);

        const auto range = ra->getNormalisableRange().getRange().getLength();
        INFO ("paramètre " << ra->getName (64).toStdString());
        CHECK (std::abs (ra->convertFrom0to1 (ra->getValue()) - rb->convertFrom0to1 (rb->getValue())) <= 1.0e-4f * range);
    }

    CHECK (restored->getRack().getOrder() == original->getRack().getOrder());
    CHECK (restored->getPresets().getCurrentName() == original->getPresets().getCurrentName());
}

TEST_CASE ("Ordre de la chaîne : tous les modules (plus de 15), retourné et inversé à l'identique", "[basics][order]")
{
    // Jusqu'à la v0.9.6, l'ordre tenait dans 64 bits (15 modules au plus) : le 16e module vidait la chaîne.
    Rack rack;
    const auto count = (int) rack.getModules().size();
    REQUIRE (count >= 16);
    CHECK ((int) rack.getOrder().size() == count);

    std::vector<int> reversed;

    for (int i = count - 1; i >= 0; --i)
        reversed.push_back (i);

    rack.setOrder (reversed);
    CHECK (rack.getOrder() == reversed);
    CHECK (rack.orderFromString (rack.orderToString (reversed)) == reversed);
}
