// Point d'entrée des tests des plugins seuls (repris de Pamplejuce, MIT, Sudara Williams, via Chrysalis).
#include <juce_gui_basics/juce_gui_basics.h>
#include <catch2/catch_session.hpp>

int main (int argc, char* argv[])
{
    juce::ScopedJuceInitialiser_GUI gui;  // MessageManager pour l'APVTS et les composants
    return Catch::Session().run (argc, argv);
}
