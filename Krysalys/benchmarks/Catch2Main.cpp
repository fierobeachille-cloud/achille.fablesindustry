// Point d'entrée des benchmarks (repris de Pamplejuce, MIT).
// Lancer : build\Release\Benchmarks.exe   (Benchmarks.exe "[budget]" pour le seul bilan CPU)

#include <juce_gui_basics/juce_gui_basics.h>
#include <catch2/catch_session.hpp>

int main (int argc, char* argv[])
{
    juce::ScopedJuceInitialiser_GUI gui;
    return Catch::Session().run (argc, argv);
}
