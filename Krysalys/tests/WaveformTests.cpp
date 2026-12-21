// Suite 3 : waveforms LED. Capture coupée tant que la bande est cachée ; colonnes min / max justes ; en bypass la
// sortie reprend exactement l'entrée ; la couleur de sortie suit les effets allumés ; l'option se range dans les
// préférences (jamais dans un preset).

#include "helpers/AudioTestHelpers.h"
#include "PluginEditor.h"

#include <catch2/catch_test_macros.hpp>

using namespace TestAudio;

namespace
{
    // Sinusoïde d'amplitude donnée pendant la durée donnée.
    void playSine (ChrysalisProcessor& p, float amplitude, double seconds)
    {
        juce::AudioBuffer<float> buffer (2, defaultBlock);
        juce::MidiBuffer midi;
        double phase = 0.0;

        for (int b = 0; b < blocksFor (seconds); ++b)
        {
            for (int i = 0; i < defaultBlock; ++i)
            {
                const auto v = amplitude * (float) std::sin (phase);
                phase += juce::MathConstants<double>::twoPi * 220.0 / defaultRate;
                buffer.setSample (0, i, v);
                buffer.setSample (1, i, v);
            }

            p.processBlock (buffer, midi);
        }
    }
}

TEST_CASE ("Waveforms : rien n'est capturé tant que la bande est cachée", "[waveforms]")
{
    auto p = makeProcessor();
    playSine (*p, 0.5f, 0.5);
    CHECK (p->getWaveformTap().getWritten() == 0);
}

TEST_CASE ("Waveforms : colonnes min / max, ~3 s pour 512 colonnes, bypass = entrée", "[waveforms]")
{
    auto p = makeProcessor();
    auto& tap = p->getWaveformTap();
    tap.setEnabled (true);
    playSine (*p, 0.5f, 1.0);

    const auto written = tap.getWritten();
    const auto expected = defaultRate / tap.getSamplesPerColumn();
    INFO (written << " colonnes pour 1 s (attendu ~" << expected << ")");
    CHECK (std::abs ((double) written - expected) < 3.0);
    CHECK (std::abs (tap.getSamplesPerColumn() * WaveformTap::columnsPerWindow / defaultRate - 3.0) < 0.05);

    const auto last = tap.read (written - 1);
    CHECK (std::abs (last.inMax - 0.5f) < 0.01f);
    CHECK (std::abs (last.inMin + 0.5f) < 0.01f);

    // Distortion poussée : la sortie change ; bypass global : elle redevient exactement l'entrée.
    set (*p, "dist_on", 1.0f);
    set (*p, "dist_drive", 90.0f);
    playSine (*p, 0.5f, 0.5);
    const auto distorted = tap.read (tap.getWritten() - 1);
    CHECK (std::abs (distorted.outMax - distorted.inMax) > 0.01f);

    set (*p, ParamIDs::bypass, 1.0f);
    playSine (*p, 0.5f, 0.5);
    const auto bypassed = tap.read (tap.getWritten() - 1);
    CHECK (bypassed.outMax == bypassed.inMax);
    CHECK (bypassed.outMin == bypassed.inMin);
}

TEST_CASE ("Waveforms : option du menu, couleur de sortie, préférence restaurée", "[waveforms][ui]")
{
    auto p = makeProcessor();
    std::unique_ptr<ChrysalisEditor> editor (dynamic_cast<ChrysalisEditor*> (p->createEditorAndMakeActive()));
    REQUIRE (editor != nullptr);
    auto& strip = editor->getWaveformStrip();
    const auto wasOn = strip.isVisible();

    if (wasOn)
        editor->toggleOption (6);

    CHECK_FALSE (p->getWaveformTap().isEnabled());

    editor->toggleOption (6);
    CHECK (strip.isVisible());
    CHECK (p->getWaveformTap().isEnabled());
    CHECK (strip.getHeight() > 0);
    CHECK_FALSE (PresetManager::isGlobal ("ledWaveforms"));  // préférence de l'interface, pas un paramètre

    playSine (*p, 0.4f, 0.5);
    strip.tick();
    CHECK (strip.getColumnsReceived() > 50);
    CHECK (strip.getOutputColour() == WaveformStrip::inputColour);  // rien d'allumé

    set (*p, "chorus_on", 1.0f);
    strip.tick();
    CHECK (strip.getOutputColour() != WaveformStrip::inputColour);

    set (*p, ParamIDs::bypass, 1.0f);
    strip.tick();
    CHECK (strip.getOutputColour() == WaveformStrip::inputColour);

    // Préférence remise comme avant le test.
    if (! wasOn)
        editor->toggleOption (6);

    CHECK (strip.isVisible() == wasOn);
    p->editorBeingDeleted (editor.get());
}

TEST_CASE ("Waveforms : capture d'écran", "[.waves]")
{
    auto p = makeProcessor();
    loadPreset (*p, "Midnight Bloom");
    std::unique_ptr<ChrysalisEditor> editor (dynamic_cast<ChrysalisEditor*> (p->createEditorAndMakeActive()));
    REQUIRE (editor != nullptr);
    const auto wasOn = editor->getWaveformStrip().isVisible();

    if (! wasOn)
        editor->toggleOption (6);

    juce::AudioBuffer<float> buffer (2, defaultBlock);
    juce::MidiBuffer midi;
    Source saw;
    saw.saw = true;

    // Notes courtes (transitoires) puis tenue, pour voir les deux.
    for (int b = 0; b < blocksFor (3.2); ++b)
    {
        saw.fill (buffer, defaultBlock);

        if ((b / 20) % 3 == 2 && b < blocksFor (2.0))
            buffer.clear();

        p->processBlock (buffer, midi);
    }

    editor->getWaveformStrip().tick();
    const auto file = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("chrysalis-waveforms.png");
    file.deleteFile();
    juce::FileOutputStream out (file);
    REQUIRE (juce::PNGImageFormat().writeImageToStream (editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f), out));
    WARN ("Capture : " << file.getFullPathName().toStdString());

    if (! wasOn)
        editor->toggleOption (6);

    p->editorBeingDeleted (editor.get());
}

TEST_CASE ("Waveforms : altération par effet, dosée par le Mix, absente effet coupé ou en bypass (Suite 5)", "[waveforms][ui]")
{
    auto p = makeProcessor();
    WaveformStrip strip (*p);
    strip.setSize (600, 76);

    auto alterationsWith = [&] (const juce::String& on, float mix)
    {
        for (auto id : { "chorus", "phaser", "eq", "dist", "bitcrusher", "lofi", "doubler", "flanger" })
            set (*p, juce::String (id) + "_on", 0.0f);

        if (on.isNotEmpty())
        {
            set (*p, on + "_on", 1.0f);
            set (*p, on + "_mix", mix);
        }

        strip.tick();
        return strip.getAlterations();
    };

    const auto none = alterationsWith ({}, 0.0f);
    CHECK (none.ghost == 0.0f);
    CHECK (none.iris == 0.0f);
    CHECK (none.warmth == 0.0f);
    CHECK (none.square == 0.0f);
    CHECK (none.steps == 0.0f);

    CHECK (alterationsWith ("chorus", 100.0f).ghost == 1.0f);
    CHECK (alterationsWith ("chorus", 50.0f).ghost == 0.5f);
    CHECK (alterationsWith ("phaser", 100.0f).iris == 1.0f);
    CHECK (alterationsWith ("dist", 100.0f).square == 1.0f);
    CHECK (alterationsWith ("bitcrusher", 100.0f).steps == 1.0f);

    // EQ : Warm (graves en avant) = chaud, Bright (aigus en avant) = froid.
    const auto eq = p->getRack().indexOf ("eq");
    p->selectMode (eq, 1);
    CHECK (alterationsWith ("eq", 100.0f).warmth > 0.2f);
    p->selectMode (eq, 2);
    CHECK (alterationsWith ("eq", 100.0f).warmth < -0.2f);

    // Bypass : plus rien.
    set (*p, ParamIDs::bypass, 1.0f);
    CHECK (alterationsWith ("dist", 100.0f).square == 0.0f);
}

TEST_CASE ("Waveforms : planche des altérations", "[.waves]")
{
    const std::vector<std::pair<juce::String, juce::String>> rows {
        { "Sans effet", {} }, { "Chorus", "chorus" }, { "Phaser", "phaser" }, { "EQ Warm", "eq" },
        { "Distortion", "dist" }, { "Bitcrusher", "bitcrusher" } };

    constexpr int width = 640, height = 76, label = 90;
    juce::Image sheet (juce::Image::RGB, width + label, height * (int) rows.size(), true, juce::SoftwareImageType());
    juce::Graphics g (sheet);

    for (size_t r = 0; r < rows.size(); ++r)
    {
        auto p = makeProcessor();

        if (rows[r].second.isNotEmpty())
        {
            set (*p, rows[r].second + "_on", 1.0f);

            if (rows[r].second == "eq")
                p->selectMode (p->getRack().indexOf ("eq"), 1);
            else
                set (*p, rows[r].second + "_mix", 100.0f);
        }

        WaveformStrip strip (*p);
        strip.setSize (width, height);
        strip.setVisible (true);

        juce::AudioBuffer<float> buffer (2, defaultBlock);
        juce::MidiBuffer midi;
        Source saw;
        saw.saw = true;

        for (int b = 0; b < blocksFor (3.2); ++b)
        {
            saw.fill (buffer, defaultBlock);
            buffer.applyGain (0.4f + 0.6f * (float) ((b / 15) % 4) / 3.0f);  // niveaux qui changent : on voit la forme

            if ((b / 20) % 4 == 3)
                buffer.clear();

            p->processBlock (buffer, midi);
        }

        strip.tick();
        g.setColour (juce::Colours::white);
        g.setFont (12.0f);
        g.drawText (rows[r].first, 4, (int) r * height, label - 8, height, juce::Justification::centredLeft);
        g.drawImageAt (strip.createComponentSnapshot (strip.getLocalBounds(), true, 1.0f), label, (int) r * height);
        strip.setVisible (false);
    }

    const auto file = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("chrysalis-waveform-alterations.png");
    file.deleteFile();
    juce::FileOutputStream out (file);
    REQUIRE (juce::PNGImageFormat().writeImageToStream (sheet, out));
    WARN ("Capture : " << file.getFullPathName().toStdString());
}

TEST_CASE ("Waveforms : ligne Différence et vues (Suite 6)", "[waveforms][ui]")
{
    auto p = makeProcessor();
    auto& tap = p->getWaveformTap();
    tap.setEnabled (true);

    // Sans effet : la sortie est l'entrée, la différence est nulle ; une distorsion poussée la fait apparaître.
    playSine (*p, 0.5f, 0.5);
    auto column = tap.read (tap.getWritten() - 1);
    CHECK (column.diffMin == 0.0f);
    CHECK (column.diffMax == 0.0f);

    set (*p, "dist_on", 1.0f);
    set (*p, "dist_drive", 90.0f);
    playSine (*p, 0.5f, 0.5);
    column = tap.read (tap.getWritten() - 1);
    CHECK (column.diffMax - column.diffMin > 0.05f);

    // Vues : entrée + sortie (2 lignes), sortie seule (1), + différence (2 ou 3). Clic sur les petits boutons.
    WaveformStrip strip (*p);
    strip.setSize (600, 76);
    CHECK (strip.getLaneCount() == 2);

    bool savedOutputOnly = false, savedDifference = false;
    strip.onViewChanged = [&] (bool o, bool d) { savedOutputOnly = o; savedDifference = d; };

    auto click = [&] (juce::Rectangle<int> r)
    {
        const auto pos = r.getCentre().toFloat();
        const juce::MouseEvent e (juce::Desktop::getInstance().getMainMouseSource(), pos, {}, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f,
                                  &strip, &strip, juce::Time::getCurrentTime(), pos, juce::Time::getCurrentTime(), 1, false);
        strip.mouseUp (e);
    };

    click (strip.getViewButtonBounds());
    CHECK (strip.isOutputOnly());
    CHECK (strip.getLaneCount() == 1);
    CHECK (savedOutputOnly);

    click (strip.getDifferenceButtonBounds());
    CHECK (strip.showsDifference());
    CHECK (strip.getLaneCount() == 2);
    CHECK (savedDifference);

    click (strip.getViewButtonBounds());
    CHECK (strip.getLaneCount() == 3);
}

TEST_CASE ("Waveforms : capture des trois lignes", "[.waves]")
{
    auto p = makeProcessor();
    loadPreset (*p, "Burning Poppy");
    WaveformStrip strip (*p);
    strip.setSize (640, 96);
    strip.setView (false, true);
    strip.setVisible (true);

    juce::AudioBuffer<float> buffer (2, defaultBlock);
    juce::MidiBuffer midi;
    Source saw;
    saw.saw = true;

    for (int b = 0; b < blocksFor (3.2); ++b)
    {
        saw.fill (buffer, defaultBlock);

        if ((b / 20) % 4 == 3)
            buffer.clear();

        p->processBlock (buffer, midi);
    }

    strip.tick();
    const auto file = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("chrysalis-waveforms-difference.png");
    file.deleteFile();
    juce::FileOutputStream out (file);
    REQUIRE (juce::PNGImageFormat().writeImageToStream (strip.createComponentSnapshot (strip.getLocalBounds(), true, 2.0f), out));
    WARN ("Capture : " << file.getFullPathName().toStdString());
    strip.setVisible (false);
}
