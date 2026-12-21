// Rend la fleur de chaque preset en PNG (taille et échelle de l'éditeur), audio en marche,
// et affiche le temps de dessin par étape. Test caché, lancé à la demande :
//   Tests.exe "[.flower]"            -> images dans %TEMP%\chrysalis-flowers
//   set CHRYSALIS_FLOWER_DIR=...     -> pour choisir le dossier

#include "helpers/AudioTestHelpers.h"
#include "ui/FlowerView.h"

#include <catch2/catch_test_macros.hpp>

using namespace TestAudio;

TEST_CASE ("Rendu de la fleur par preset", "[.flower]")
{
    const auto dirFromEnv = juce::SystemStats::getEnvironmentVariable ("CHRYSALIS_FLOWER_DIR", {});
    const auto folder = dirFromEnv.isNotEmpty() ? juce::File (dirFromEnv)
                                                : juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("chrysalis-flowers");
    folder.createDirectory();

    constexpr float scale = 1.25f;
    auto p = makeProcessor();

    for (int i = 0; i < p->getPresets().getNumPresets(); ++i)
    {
        p->getPresets().load (i);
        const auto name = p->getPresets().getName (i);

        FlowerView flower (*p);
        flower.setSize (640, 608);

        Source saw;
        saw.saw = true;
        Stats s;
        juce::Image frame;

        // 3 s d'animation à 30 images/s.
        for (int f = 0; f < 90; ++f)
        {
            process (*p, &saw, 3, s);
            flower.advance (1.0f / 30.0f);
            frame = flower.createComponentSnapshot (flower.getLocalBounds(), true, scale);
        }

        const auto file = folder.getChildFile (name.removeCharacters (" ") + ".png");
        file.deleteFile();
        juce::FileOutputStream out (file);
        REQUIRE (juce::PNGImageFormat().writeImageToStream (frame, out));

        const auto& st = flower.getStageMs();
        UNSCOPED_INFO (name.toStdString() << " : " << flower.getLastRenderMs() << " ms par image (pixels " << st[0]
                                          << ", post " << st[1] << ", suivi " << st[5] << ") -> "
                                          << file.getFullPathName().toStdString());
    }

    WARN ("Images écrites dans " << folder.getFullPathName().toStdString());
}
