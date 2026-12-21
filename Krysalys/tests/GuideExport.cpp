// Exporte les pages du manuel (bouton « ? ») en images JPEG, pour le PDF de la page de vente. Test caché :
//   Tests.exe "[.guide]"   -> pages dans CHRYSALIS_GUIDE_DIR (ou %TEMP%\chrysalis-guide)
// puis : python tools/images_to_pdf.py <dossier> docs/manuel/Chrysalis-guide.pdf

#include "helpers/AudioTestHelpers.h"
#include "PluginEditor.h"

#include <catch2/catch_test_macros.hpp>

using namespace TestAudio;

TEST_CASE ("Export du manuel en images", "[.guide]")
{
    const auto dirFromEnv = juce::SystemStats::getEnvironmentVariable ("CHRYSALIS_GUIDE_DIR", {});
    const auto folder = dirFromEnv.isNotEmpty() ? juce::File (dirFromEnv)
                                                : juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("chrysalis-guide");
    folder.createDirectory();

    auto p = makeProcessor();
    GuideOverlay guide (ChrysalisEditor::guideEffects (p->getRack()));
    guide.setFlipPresets (ChrysalisEditor::flipPresetCards (p->getPresets()));

    // Page A4 paysage approximative, rendue à 2x pour un PDF net.
    constexpr int width = 960, height = 640, scale = 2;

    for (int page = 0; page < guide.getNumPages(); ++page)
    {
        juce::Image image (juce::Image::RGB, width * scale, height * scale, true, juce::SoftwareImageType());

        {
            juce::Graphics g (image);
            g.addTransform (juce::AffineTransform::scale ((float) scale));
            g.fillAll (Theme::background);
            auto card = juce::Rectangle<float> (0.0f, 0.0f, (float) width, (float) height).reduced (24.0f);
            g.setColour (Theme::panel);
            g.fillRoundedRectangle (card, 12.0f);
            g.setColour (Theme::cyan.withAlpha (0.4f));
            g.drawRoundedRectangle (card.reduced (0.5f), 12.0f, 1.0f);
            guide.paintPage (g, card.reduced (8.0f), page);

            g.setColour (Theme::textDim);
            g.setFont (Theme::mono (12.0f));
            g.drawText ("CHRYSALIS  //  " + juce::String (page + 1) + " / " + juce::String (guide.getNumPages()),
                        card.removeFromBottom (24.0f).reduced (16.0f, 0.0f), juce::Justification::centredRight, false);
        }

        const auto file = folder.getChildFile ("page-" + juce::String (page + 1).paddedLeft ('0', 2) + ".jpg");
        file.deleteFile();
        juce::FileOutputStream out (file);
        juce::JPEGImageFormat jpeg;
        jpeg.setQuality (0.92f);
        REQUIRE (jpeg.writeImageToStream (image, out));
    }

    WARN ("Pages écrites dans " << folder.getFullPathName().toStdString());
}
