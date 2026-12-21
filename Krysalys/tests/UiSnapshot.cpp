// Captures de l'interface (écran principal et réglages avancés, 100 % et 150 %). Test caché, lancé à la demande :
//   Tests.exe "[.ui]"   -> PNG dans CHRYSALIS_UI_DIR (ou %TEMP%\chrysalis-ui), préfixe CHRYSALIS_UI_PREFIX

#include "helpers/AudioTestHelpers.h"
#include "PluginEditor.h"

#include <catch2/catch_test_macros.hpp>

using namespace TestAudio;

namespace
{
    juce::File captureFolder()
    {
        const auto dirFromEnv = juce::SystemStats::getEnvironmentVariable ("CHRYSALIS_UI_DIR", {});
        auto folder = dirFromEnv.isNotEmpty() ? juce::File (dirFromEnv)
                                              : juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("chrysalis-ui");
        folder.createDirectory();
        return folder;
    }

    void writePng (const juce::Image& image, const juce::File& file)
    {
        file.deleteFile();
        juce::FileOutputStream out (file);
        REQUIRE (juce::PNGImageFormat().writeImageToStream (image, out));
        WARN ("Capture : " << file.getFullPathName().toStdString());
    }
}

TEST_CASE ("Captures de l'interface", "[.ui]")
{
    const auto folder = captureFolder();
    const auto prefix = juce::SystemStats::getEnvironmentVariable ("CHRYSALIS_UI_PREFIX", "interface");

    auto p = makeProcessor();
    loadPreset (*p, "Midnight Bloom");
    set (*p, "chorus_macro", 70.0f);

    auto* editor = dynamic_cast<ChrysalisEditor*> (p->createEditorAndMakeActive());
    REQUIRE (editor != nullptr);

    Source saw;
    saw.saw = true;
    Stats s;

    for (const auto advanced : { false, true })
    {
        editor->setAdvanced (advanced);
        process (*p, &saw, 40, s);
        editor->advanceAnimation (1.5f);

        for (const auto scale : { 1.0f, 1.5f })
            writePng (editor->createComponentSnapshot (editor->getLocalBounds(), true, scale),
                      folder.getChildFile (prefix + (advanced ? "-avance-" : "-principal-") + juce::String (juce::roundToInt (scale * 100)) + ".png"));
    }

    // Mise en page compacte (fleur masquée), un effet verrouillé, puis le panneau EFFECTS par-dessus.
    editor->setAdvanced (false);
    p->setModuleLocked (p->getRack().indexOf ("dist"), true);
    p->setModuleVisible (p->getRack().indexOf ("halftime"), false);
    editor->setFlowerHidden (true, false);
    editor->advanceAnimation (0.2f);
    writePng (editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f), folder.getChildFile (prefix + "-compact-100.png"));

    editor->showEffectsMenu (true);
    writePng (editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f), folder.getChildFile (prefix + "-effets-100.png"));
    editor->showEffectsMenu (false);

    // Manuel « ? » : page d'entrée en fenêtre compacte, puis une carte d'effet en grande fenêtre.
    editor->showGuide (true);
    writePng (editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f), folder.getChildFile (prefix + "-guide-compact-100.png"));
    editor->setFlowerHidden (false, false);
    editor->showGuide (true);
    writePng (editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f), folder.getChildFile (prefix + "-guide-100.png"));
    editor->showGuide (false);

    // Preset HalfTime (en tête de chaîne) : sa bande sur l'écran principal, puis sa vue dans les réglages avancés.
    p->setModuleVisible (p->getRack().indexOf ("halftime"), true);
    loadPreset (*p, "Frozen Lotus");
    process (*p, &saw, 120, s);
    editor->advanceAnimation (0.2f);
    writePng (editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f), folder.getChildFile (prefix + "-halftime-principal-100.png"));
    editor->setAdvanced (true);
    editor->advanceAnimation (0.1f);
    writePng (editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f), folder.getChildFile (prefix + "-halftime-avance-100.png"));

    // Le panneau HalfTime entier (plus haut que la fenêtre) : groupes TIMING / SOUND.
    {
        std::function<ModulePanel* (juce::Component&)> findFirstPanel = [&] (juce::Component& c) -> ModulePanel*
        {
            if (auto* panel = dynamic_cast<ModulePanel*> (&c); panel != nullptr)
                for (auto* child : panel->getChildren())
                    if (dynamic_cast<HalftimeView*> (child) != nullptr)
                        return panel;

            for (auto* child : c.getChildren())
                if (auto* found = findFirstPanel (*child))
                    return found;

            return nullptr;
        };

        if (auto* panel = findFirstPanel (*editor))
            writePng (panel->createComponentSnapshot (panel->getLocalBounds(), true, 1.0f), folder.getChildFile (prefix + "-halftime-panneau-100.png"));
    }
    editor->setAdvanced (false);

    // Bypass : fleur figée en noir et blanc.
    set (*p, ParamIDs::bypass, 1.0f);
    process (*p, &saw, 10, s);
    editor->advanceAnimation (0.5f);
    writePng (editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f), folder.getChildFile (prefix + "-bypass-100.png"));

    // Catalogue Space : Delay et Reverb sur l'écran principal, puis le panneau Reverb entier (groupes SPACE / COLOR).
    set (*p, ParamIDs::bypass, 0.0f);
    p->setModuleVisible (p->getRack().indexOf ("delay"), true);
    p->setModuleVisible (p->getRack().indexOf ("reverb"), true);
    p->setModuleVisible (p->getRack().indexOf ("stereo"), true);
    p->setModuleVisible (p->getRack().indexOf ("halftime"), false);
    loadPreset (*p, "Echo Lily");
    set (*p, "reverb_on", 1.0f);
    process (*p, &saw, 60, s);
    editor->advanceAnimation (0.3f);
    writePng (editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f), folder.getChildFile (prefix + "-space-principal-100.png"));

    {
        for (const juce::String id : { "reverb", "stereo" })
        {
            std::function<juce::Component* (juce::Component&)> findStrip = [&] (juce::Component& c) -> juce::Component*
            {
                if (dynamic_cast<EffectStrip*> (&c) != nullptr && c.getComponentID() == id)
                    return &c;

                for (auto* child : c.getChildren())
                    if (auto* found = findStrip (*child))
                        return found;

                return nullptr;
            };

            if (auto* strip = findStrip (*editor))
                writePng (strip->createComponentSnapshot (strip->getLocalBounds(), true, 1.5f), folder.getChildFile (prefix + "-" + id + "-bande-150.png"));
        }
    }

    editor->setAdvanced (true);
    editor->advanceAnimation (0.1f);

    {
        for (const juce::String id : { "reverb", "stereo" })
        {
            std::function<juce::Component* (juce::Component&)> findPanel = [&] (juce::Component& c) -> juce::Component*
            {
                if (dynamic_cast<ModulePanel*> (&c) != nullptr && c.getComponentID() == id)
                    return &c;

                for (auto* child : c.getChildren())
                    if (auto* found = findPanel (*child))
                        return found;

                return nullptr;
            };

            if (auto* panel = findPanel (*editor))
                writePng (panel->createComponentSnapshot (panel->getLocalBounds(), true, 1.0f), folder.getChildFile (prefix + "-" + id + "-panneau-100.png"));
        }
    }

    editor->setAdvanced (false);

    // Advanced en colonnes (v12 §3) : 5 effets, puis les 8 avec la vue défilée vers la droite, à 100 et 150 %.
    {
        loadPreset (*p, "Midnight Bloom");
        editor->setFlowerHidden (false, false);
        editor->setAdvanced (true);
        process (*p, &saw, 20, s);
        editor->advanceAnimation (0.3f);

        for (const auto scale : { 1.0f, 1.5f })
            writePng (editor->createComponentSnapshot (editor->getLocalBounds(), true, scale),
                      folder.getChildFile (prefix + "-advanced-v12-5-effets-" + juce::String (juce::roundToInt (scale * 100)) + ".png"));

        for (int i = 0; i < (int) p->getRack().getModules().size(); ++i)
            p->setModuleVisible (i, true);

        editor->advanceAnimation (0.3f);
        auto& viewport = editor->getAdvancedViewport();
        viewport.setViewPosition (viewport.getViewedComponent()->getWidth(), 0);
        editor->advanceAnimation (0.1f);

        for (const auto scale : { 1.0f, 1.5f })
            writePng (editor->createComponentSnapshot (editor->getLocalBounds(), true, scale),
                      folder.getChildFile (prefix + "-advanced-v12-8-effets-" + juce::String (juce::roundToInt (scale * 100)) + ".png"));

        editor->setFlowerHidden (true, false);
        editor->advanceAnimation (0.1f);
        writePng (editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f), folder.getChildFile (prefix + "-advanced-v12-compact-100.png"));
        editor->setAdvanced (false);
    }

    // Presets utilisateur : formulaire d'enregistrement, puis question « remplacer ? ».
    editor->getPresetDialog().showForm ("Save preset", "Moss Iris", { "Melody", "Bass" }, "Melody", { "bass", "melody", "texture" },
                                        { "texture" }, "Save", nullptr);
    writePng (editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f), folder.getChildFile (prefix + "-preset-save-100.png"));
    editor->getPresetDialog().showQuestion ("Preset exists", "\"Moss Iris\" is already in your presets. Replace it?",
                                            { { "Replace", nullptr, true }, { "Rename", nullptr }, { "Cancel", nullptr } });
    writePng (editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f), folder.getChildFile (prefix + "-preset-question-100.png"));
    editor->getPresetDialog().close();

    // Navigateur de presets : liste complète, puis une recherche.
    editor->openPresetBrowser();
    writePng (editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f), folder.getChildFile (prefix + "-navigateur-100.png"));
    editor->getPresetBrowser().setSearch ("iris");
    writePng (editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f), folder.getChildFile (prefix + "-navigateur-recherche-100.png"));
    editor->getPresetBrowser().close();

    p->editorBeingDeleted (editor);
    delete editor;
}
