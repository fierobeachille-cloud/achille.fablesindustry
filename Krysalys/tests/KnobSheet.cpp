// Planche de comparaison des knobs (brief v12 §2.1) : le même knob dessiné avec les 4 styles de KnobStyle, aux valeurs
// 0, 35, 70, 100 et éteint, en 64 px (taille des macros) et 44 px (petite taille), dans la couleur du Hyper Chorus.
// Coût de dessin de chaque style mesuré (rendu logiciel). Test caché, lancé à la demande :
//   Tests.exe "[.knobs]"  -> Claude outputs/knobs-comparaison.png

#include "helpers/AudioTestHelpers.h"
#include "ui/fables/BloomKnobLookAndFeel.h"

#include <catch2/catch_test_macros.hpp>

TEST_CASE ("Planche de comparaison des knobs", "[.knobs]")
{

    struct Style
    {
        KnobStyle style;
        const char* name;
    };

    const Style styles[] { { KnobStyle::floraison, "1. FLORAISON (actuel)" }, { KnobStyle::thinArc, "2. ARC FIN" },
                           { KnobStyle::haloLed, "3. HALO LED" }, { KnobStyle::segments, "4. SEGMENTS" } };
    const float values[] { 0.0f, 0.35f, 0.70f, 1.0f, 0.70f };  // le dernier : éteint
    const char* columnNames[] { "0", "35", "70", "100", "ÉTEINT", "70 (44 PX)" };

    constexpr int big = 64, small = 44, cell = 96, labelWidth = 190, top = 70, rowHeight = 110;
    const auto width = labelWidth + cell * 6 + 20, height = top + rowHeight * 4 + 20;
    juce::Image sheet (juce::Image::ARGB, width, height, true, juce::SoftwareImageType());
    juce::Graphics g (sheet);
    g.fillAll (Fables::panel);
    g.setColour (Fables::ink);
    g.setFont (Fables::title (16.0f));
    g.drawText ("KNOBS : 4 STYLES (couleur du Hyper Chorus)", 20, 14, width - 40, 24, juce::Justification::centredLeft, false);
    g.setFont (Fables::label (11.0f));
    g.setColour (Fables::inkMuted);

    for (int c = 0; c < 6; ++c)
        g.drawText (juce::String::fromUTF8 (columnNames[c]), labelWidth + c * cell, top - 22, cell, 16, juce::Justification::centred, false);

    juce::String costs;

    for (int row = 0; row < 4; ++row)
    {
        BloomKnobLookAndFeel lookAndFeel (Fables::chorus);
        lookAndFeel.setStyleOverride (styles[row].style);
        lookAndFeel.setLevel (0.5f);
        const auto y = top + row * rowHeight;

        g.setColour (Fables::ink);
        g.setFont (Fables::label (12.0f));
        g.drawText (styles[row].name, 20, y, labelWidth - 20, rowHeight - 20, juce::Justification::centredLeft, false);

        for (int c = 0; c < 6; ++c)
        {
            juce::Slider knob;
            knob.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
            knob.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
            knob.setRange (0.0, 100.0);
            knob.setLookAndFeel (&lookAndFeel);
            const auto size = c == 5 ? small : big;
            knob.setSize (size, size);
            knob.setValue (100.0 * (c == 5 ? 0.70f : values[c]), juce::dontSendNotification);
            knob.setEnabled (c != 4);

            const auto image = knob.createComponentSnapshot (knob.getLocalBounds(), true, 2.0f);
            const auto x = labelWidth + c * cell + (cell - size) / 2;
            g.drawImage (image, juce::Rectangle<float> ((float) x, (float) (y + (rowHeight - 20 - size) / 2), (float) size, (float) size));
            knob.setLookAndFeel (nullptr);
        }

        // Coût : 300 dessins d'un knob de 64 px dans une image logicielle.
        juce::Slider knob;
        knob.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        knob.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        knob.setRange (0.0, 100.0);
        knob.setLookAndFeel (&lookAndFeel);
        knob.setSize (big, big);
        juce::Image target (juce::Image::ARGB, big, big, true, juce::SoftwareImageType());
        const auto start = juce::Time::getHighResolutionTicks();

        for (int i = 0; i < 300; ++i)
        {
            knob.setValue ((double) (i % 100), juce::dontSendNotification);
            juce::Graphics tg (target);
            knob.paintEntireComponent (tg, false);
        }

        const auto ms = 1000.0 * juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - start) / 300.0;
        knob.setLookAndFeel (nullptr);
        costs << styles[row].name << " : " << juce::String (ms, 3) << " ms par dessin (64 px)\n";
        g.setColour (Fables::inkMuted);
        g.setFont (Fables::value (10.0f));
        g.drawText (juce::String (ms, 3) + " ms / dessin", 20, y + rowHeight - 44, labelWidth - 20, 16, juce::Justification::centredLeft, false);
    }

    const auto folder = juce::File (__FILE__).getParentDirectory().getParentDirectory().getChildFile ("Claude outputs");
    folder.createDirectory();
    const auto file = folder.getChildFile ("knobs-comparaison.png");
    file.deleteFile();
    juce::FileOutputStream out (file);
    REQUIRE (juce::PNGImageFormat().writeImageToStream (sheet, out));
    WARN ("Planche : " << file.getFullPathName().toStdString() << "\n" << costs.toStdString());
}
