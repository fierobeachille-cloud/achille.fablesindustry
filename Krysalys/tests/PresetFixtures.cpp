// Fixtures de migration (brief v14 §0.3) : l'état complet de chaque preset d'usine, tel que le plugin le sauvegarde,
// avant les changements de v13 (Amount commun, nouveaux modes). Les tests de migration (P7) relisent ces fichiers.
//   Tests.exe "[.fixtures-write]"   -> tests/fixtures/presets-<version>/<preset>.xml
// Écrit avec le code de la v0.9.25 : mêmes presets et mêmes paramètres que la v0.9.24 (seule l'interface a changé).

#include "helpers/AudioTestHelpers.h"

#include <catch2/catch_test_macros.hpp>

using namespace TestAudio;

TEST_CASE ("Fixtures : état de chaque preset d'usine", "[.fixtures-write]")
{
    const auto folder = juce::File (__FILE__).getParentDirectory().getChildFile ("fixtures/presets-v0.9.24");
    folder.createDirectory();

    auto reference = makeProcessor();
    int written = 0;

    for (int i = 0; i < reference->getPresets().getNumPresets(); ++i)
    {
        auto p = makeProcessor();
        p->getPresets().load (i);

        juce::MemoryBlock state;
        p->getStateInformation (state);
        const auto xml = juce::AudioProcessor::getXmlFromBinary (state.getData(), (int) state.getSize());
        REQUIRE (xml != nullptr);

        const auto file = folder.getChildFile (juce::File::createLegalFileName (p->getPresets().getName (i)) + ".xml");
        REQUIRE (xml->writeTo (file));
        ++written;
    }

    WARN (written << " presets écrits dans " << folder.getFullPathName().toStdString());
}
