// Point d'entrée des tests (repris de Pamplejuce, MIT). Tous les fichiers de tests/ sont compilés ensemble.
// Lancer : build\Release\Tests.exe   (ou Tests.exe "[tag]" pour un seul groupe ; "[.flower]" pour rendre la fleur)

#include <juce_gui_basics/juce_gui_basics.h>
#include <catch2/catch_session.hpp>

#include "PluginEditor.h"

int main (int argc, char* argv[])
{
    // MessageManager pour l'APVTS, les composants et les images.
    juce::ScopedJuceInitialiser_GUI gui;

    // Préférences de l'interface (fleur masquée, waveforms, taille de fenêtre) : fichier temporaire, repris à zéro à
    // chaque lancement. Les tests ne touchent jamais les préférences de l'utilisateur (Suite 4).
    auto& prefs = ChrysalisEditor::preferencesFileOverride();
    prefs = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("chrysalis-test-preferences.xml");
    prefs.deleteFile();

    return Catch::Session().run (argc, argv);
}
