// Presets utilisateur (brief v12 §7.7) : aller-retour, versions antérieure et « future », fichiers corrompus,
// doublons, caractères spéciaux, .bak, packs, 500 presets, projets indépendants, identifiants publiés figés.

#include "helpers/AudioTestHelpers.h"
#include "state/UserPresets.h"

#include <catch2/catch_test_macros.hpp>

using namespace TestAudio;

namespace
{
    juce::File dataFolder() { return juce::File (__FILE__).getParentDirectory().getChildFile ("data"); }

    // Dossier de bibliothèque jetable, supprimé à la fin du test.
    struct TempLibrary
    {
        juce::TemporaryFile folder { juce::String(), juce::TemporaryFile::useHiddenFile };
        UserPresetLibrary library { folder.getFile() };

        ~TempLibrary() { folder.getFile().deleteRecursively(); }
    };

    std::vector<float> allValues (ChrysalisProcessor& p)
    {
        std::vector<float> values;

        for (auto* parameter : p.getParameters())
            if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (parameter))
                if (! PresetManager::isGlobal (ranged->getParameterID()))
                    values.push_back (ranged->getValue());

        return values;
    }

    juce::StringArray visibleIds (ChrysalisProcessor& p)
    {
        juce::StringArray ids;
        const auto visible = p.getVisibleModules();

        for (size_t i = 0; i < visible.size(); ++i)
            if (visible[i])
                ids.add (p.getRack().getModules()[i]->getInfo().id);

        return ids;
    }

    bool loadInto (ChrysalisProcessor& q, UserPresetLibrary& library, const juce::String& name)
    {
        const auto* entry = library.find (name);

        if (entry == nullptr)
            return false;

        PresetFormat::Loaded loaded;

        if (! library.load (*entry, q.apvts, q.getRack(), loaded))
            return false;

        q.getPresets().apply (loaded.preset, &loaded.visible);
        return true;
    }
}

TEST_CASE ("Presets utilisateur : aller-retour identique (réglages, ordre, affichage, Dry / Wet)", "[userpresets]")
{
    TempLibrary temp;
    auto p = makeProcessor();
    loadPreset (*p, "Burning Poppy");
    set (*p, "reverb_shimmer", 61.0f);
    set (*p, ParamIDs::amount, 72.0f);
    p->setModuleVisible (p->getRack().indexOf ("stereo"), true);

    REQUIRE (temp.library.save ("My Bloom", "Melody", { "melody", "texture" }, p->apvts, p->getRack(), visibleIds (*p), false)
             == UserPresetLibrary::SaveResult::saved);

    auto q = makeProcessor();
    temp.library.scan();
    REQUIRE (loadInto (*q, temp.library, "My Bloom"));

    const auto a = allValues (*p), b = allValues (*q);
    REQUIRE (a.size() == b.size());

    for (size_t i = 0; i < a.size(); ++i)
        CHECK (std::abs (a[i] - b[i]) < 1.0e-4f);

    CHECK (q->getRack().getOrder() == p->getRack().getOrder());
    CHECK (visibleIds (*q) == visibleIds (*p));

    const auto* entry = temp.library.find ("My Bloom");
    REQUIRE (entry != nullptr);
    CHECK (entry->tags == juce::StringArray { "melody", "texture" });
    CHECK (entry->uuid.isNotEmpty());
    CHECK (entry->file.getFullPathName().contains ("Melody"));
}

TEST_CASE ("Presets utilisateur : fichier d'une version antérieure et d'une version future", "[userpresets]")
{
    TempLibrary temp;
    auto p = makeProcessor();

    SECTION ("version 0 (sans numéro) : se charge")
    {
        const auto xml = juce::XmlDocument::parse (dataFolder().getChildFile ("presets/v0-sans-version.chrysalispreset"));
        REQUIRE (xml != nullptr);
        PresetFormat::Loaded loaded;
        REQUIRE (PresetFormat::read (*xml, p->apvts, p->getRack(), loaded));
        p->getPresets().apply (loaded.preset, &loaded.visible);
        CHECK (p->apvts.getRawParameterValue ("dist_drive")->load() == 42.0f);
        CHECK (p->apvts.getRawParameterValue ("chorus_mix")->load() == 33.0f);
        CHECK (p->apvts.getRawParameterValue ("dist_on")->load() >= 0.5f);
        CHECK (loaded.preset.tag == "Bass");
    }

    SECTION ("version future : inconnus ignorés au chargement, conservés à la réécriture")
    {
        temp.library.getUserFolder().getChildFile ("Melody").createDirectory();
        const auto copy = temp.library.getUserFolder().getChildFile ("Melody/Future Rose.chrysalispreset");
        REQUIRE (dataFolder().getChildFile ("presets/v2-futur.chrysalispreset").copyFileTo (copy));
        temp.library.scan();
        REQUIRE (temp.library.find ("Future Rose") != nullptr);

        PresetFormat::Loaded loaded;
        REQUIRE (temp.library.load (*temp.library.find ("Future Rose"), p->apvts, p->getRack(), loaded));
        CHECK (loaded.unknownEffects.contains ("chimera"));
        p->getPresets().apply (loaded.preset, &loaded.visible);
        CHECK (p->apvts.getRawParameterValue ("chorus_mix")->load() == 45.0f);
        CHECK (p->apvts.getRawParameterValue (ParamIDs::amount)->load() == 80.0f);

        // Réécriture (Update) : l'effet inconnu, le réglage inconnu, l'attribut et le bloc inconnus restent.
        REQUIRE (temp.library.save ("Future Rose", "Melody", { "melody" }, p->apvts, p->getRack(), visibleIds (*p), true)
                 == UserPresetLibrary::SaveResult::saved);
        const auto rewritten = juce::XmlDocument::parse (copy);
        REQUIRE (rewritten != nullptr);
        CHECK (rewritten->getChildByAttribute ("id", "chimera") != nullptr);
        CHECK (rewritten->getStringAttribute ("futureAttribute") == "kept");
        CHECK (rewritten->getChildByName ("FutureBlock") != nullptr);
        CHECK (rewritten->getStringAttribute ("created") == "2027-01-01T00:00:00.000Z");

        auto* chorus = rewritten->getChildByAttribute ("id", "chorus");
        REQUIRE (chorus != nullptr);
        CHECK (chorus->getChildByAttribute ("id", "futureknob") != nullptr);
        CHECK (juce::File (copy.getFullPathName() + ".bak").existsAsFile());
    }
}

TEST_CASE ("Presets utilisateur : jamais d'écrasement silencieux, noms spéciaux, fichier corrompu", "[userpresets]")
{
    TempLibrary temp;
    auto p = makeProcessor();
    const auto visible = visibleIds (*p);
    using R = UserPresetLibrary::SaveResult;

    CHECK (temp.library.save ("Lune", "Melody", {}, p->apvts, p->getRack(), visible, false) == R::saved);
    CHECK (temp.library.save ("lune", "Melody", {}, p->apvts, p->getRack(), visible, false) == R::nameExists);
    CHECK (temp.library.save ("Lune", "Melody", {}, p->apvts, p->getRack(), visible, true) == R::saved);
    CHECK (juce::File (temp.library.find ("Lune")->file.getFullPathName() + ".bak").existsAsFile());

    // Accents, espaces, caractères interdits dans un nom de fichier : le nom affiché reste intact.
    const juce::String special = juce::CharPointer_UTF8 ("Été / Lune: rose? \"d\xc3\xa9\"");
    CHECK (temp.library.save (special, "Bass", {}, p->apvts, p->getRack(), visible, false) == R::saved);
    temp.library.scan();
    CHECK (temp.library.find (special) != nullptr);

    // Un fichier corrompu est ignoré, signalé, sans planter.
    temp.library.getUserFolder().getChildFile ("Melody/Broken.chrysalispreset").replaceWithText ("<ChrysalisPreset name=");
    temp.library.scan();
    CHECK (temp.library.getProblems().contains ("Broken.chrysalispreset"));
    CHECK (temp.library.getEntries().size() == 2);
}

TEST_CASE ("Presets utilisateur : renommer, dupliquer, favori, supprimer puis annuler", "[userpresets]")
{
    TempLibrary temp;
    auto p = makeProcessor();
    REQUIRE (temp.library.save ("Iris A", "Melody", {}, p->apvts, p->getRack(), visibleIds (*p), false) == UserPresetLibrary::SaveResult::saved);

    REQUIRE (temp.library.rename (*temp.library.find ("Iris A"), "Iris B"));
    CHECK (temp.library.find ("Iris A") == nullptr);
    REQUIRE (temp.library.find ("Iris B") != nullptr);

    REQUIRE (temp.library.duplicate (*temp.library.find ("Iris B")));
    REQUIRE (temp.library.find ("Iris B copy") != nullptr);
    CHECK (temp.library.find ("Iris B copy")->uuid != temp.library.find ("Iris B")->uuid);

    REQUIRE (temp.library.setFavorite (*temp.library.find ("Iris B copy"), true));
    CHECK (temp.library.getEntries().front().name == "Iris B copy");  // favoris en tête

    REQUIRE (temp.library.remove (*temp.library.find ("Iris B")));
    CHECK (temp.library.find ("Iris B") == nullptr);
    REQUIRE (temp.library.restoreLastDeleted());
    CHECK (temp.library.find ("Iris B") != nullptr);
}

TEST_CASE ("Presets utilisateur : export et import d'un pack, doublons", "[userpresets]")
{
    TempLibrary source, destination;
    auto p = makeProcessor();
    const auto visible = visibleIds (*p);
    source.library.save ("Pack One", "Melody", {}, p->apvts, p->getRack(), visible, false);
    source.library.save ("Pack Two", "Bass", {}, p->apvts, p->getRack(), visible, false);

    const auto pack = source.folder.getFile().getChildFile ("export.chrysalispack");
    REQUIRE (source.library.exportPack (source.library.getEntries(), pack));

    CHECK (destination.library.import (pack, true) == 2);
    CHECK (destination.library.getEntries().size() == 2);

    // Même uuid : remplacer garde 2 presets ; garder les deux en fait 4.
    CHECK (destination.library.import (pack, false) == 2);
    CHECK (destination.library.getEntries().size() == 2);
    CHECK (destination.library.import (pack, true) == 2);
    CHECK (destination.library.getEntries().size() == 4);
}

TEST_CASE ("Presets utilisateur : 500 presets se listent vite", "[userpresets]")
{
    TempLibrary temp;
    auto p = makeProcessor();
    const auto xml = PresetFormat::capture (p->apvts, p->getRack(), visibleIds (*p), nullptr);
    const auto folder = temp.library.getUserFolder().getChildFile ("Melody");
    folder.createDirectory();

    for (int i = 0; i < 500; ++i)
    {
        xml->setAttribute ("name", "Preset " + juce::String (i));
        xml->setAttribute ("uuid", juce::Uuid().toString());
        xml->writeTo (folder.getChildFile ("Preset " + juce::String (i) + ".chrysalispreset"));
    }

    const auto start = juce::Time::getMillisecondCounterHiRes();
    temp.library.scan();
    const auto ms = juce::Time::getMillisecondCounterHiRes() - start;
    INFO ("500 presets lus en " << ms << " ms");
    CHECK (temp.library.getEntries().size() == 500);
    CHECK (ms < 3000.0);
}

TEST_CASE ("Presets utilisateur : supprimer un preset ne change pas un projet enregistré", "[userpresets]")
{
    TempLibrary temp;
    auto p = makeProcessor();
    loadPreset (*p, "Echo Lily");
    temp.library.save ("Projet", "Melody", {}, p->apvts, p->getRack(), visibleIds (*p), false);
    temp.library.scan();
    loadInto (*p, temp.library, "Projet");

    juce::MemoryBlock project;
    p->getStateInformation (project);
    temp.library.remove (*temp.library.find ("Projet"));

    auto q = makeProcessor();
    q->setStateInformation (project.getData(), (int) project.getSize());
    const auto a = allValues (*p), b = allValues (*q);
    REQUIRE (a.size() == b.size());

    for (size_t i = 0; i < a.size(); ++i)
        CHECK (std::abs (a[i] - b[i]) < 1.0e-4f);
}

TEST_CASE ("Presets utilisateur : copie de sécurité à chaque nouvelle version, 5 gardées", "[userpresets]")
{
    TempLibrary temp;
    auto p = makeProcessor();
    temp.library.save ("Safe", "Melody", {}, p->apvts, p->getRack(), visibleIds (*p), false);
    const auto backups = temp.library.getRoot().getChildFile ("Backup");

    temp.library.backupIfNewVersion ("1.0.0");
    CHECK (backups.findChildFiles (juce::File::findDirectories, false).size() == 1);
    temp.library.backupIfNewVersion ("1.0.0");  // même version : rien de plus
    CHECK (backups.findChildFiles (juce::File::findDirectories, false).size() == 1);

    // Dossiers plus anciens fabriqués à la main : on n'en garde que 5.
    for (int i = 0; i < 6; ++i)
        backups.getChildFile ("2020-01-0" + juce::String (i + 1) + "_000000").createDirectory();

    temp.library.backupIfNewVersion ("1.1.0");
    CHECK (backups.findChildFiles (juce::File::findDirectories, false).size() == 5);
    CHECK (temp.library.getUserFolder().getChildFile ("Melody/Safe.chrysalispreset").existsAsFile());
}

TEST_CASE ("Presets utilisateur : « modifié », enregistrer puis recharger depuis le processeur", "[userpresets]")
{
    TempLibrary temp;
    auto p = makeProcessor();
    p->setUserPresetRoot (temp.library.getRoot());
    p->getPresets().load (1);

    CHECK_FALSE (p->getPresets().isModified());
    CHECK_FALSE (p->getPresets().isUserPreset());

    // Output et bypass ne comptent pas ; un réglage d'effet, si.
    p->apvts.getParameter (ParamIDs::outputGain)->setValueNotifyingHost (0.2f);
    CHECK_FALSE (p->getPresets().isModified());

    auto* mix = p->apvts.getParameter ("chorus_mix");
    REQUIRE (mix != nullptr);
    mix->setValueNotifyingHost (mix->getValue() > 0.5f ? 0.1f : 0.9f);
    CHECK (p->getPresets().isModified());

    // Enregistrer : devient le preset courant, utilisateur, non modifié.
    using R = UserPresetLibrary::SaveResult;
    REQUIRE (p->saveUserPreset ("Moss Iris", "Melody", { "Dark" }, false) == R::saved);
    CHECK (p->getPresets().isUserPreset());
    CHECK_FALSE (p->getPresets().isModified());
    CHECK (p->getPresets().getCurrentIndex() == -1);
    CHECK (p->saveUserPreset ("Moss Iris", "Melody", {}, false) == R::nameExists);

    const auto saved = allValues (*p);

    // Changer de preset, puis recharger le preset utilisateur : mêmes valeurs, non modifié.
    p->getPresets().load (2);
    CHECK_FALSE (p->getPresets().isUserPreset());
    p->getUserPresets().scan();
    const auto* entry = p->getUserPresets().find ("Moss Iris");
    REQUIRE (entry != nullptr);
    REQUIRE (p->loadUserPreset (*entry));
    CHECK (p->getPresets().isUserPreset());
    CHECK_FALSE (p->getPresets().isModified());
    CHECK (p->apvts.state.getProperty (StateIDs::preset).toString() == "Moss Iris");

    const auto loaded = allValues (*p);
    REQUIRE (loaded.size() == saved.size());

    for (size_t i = 0; i < saved.size(); ++i)
        CHECK (std::abs (loaded[i] - saved[i]) < 1.0e-3f);
}

TEST_CASE ("Identifiants publiés : aucun effet, mode ni paramètre ne disparaît (v12 §7.4)", "[userpresets][ids]")
{
    // Liste figée : effect:<id>, mode:<id>:<nom>, param:<id>. Une ligne qui ne correspond plus = test en échec.
    auto p = makeProcessor();
    const auto lines = juce::StringArray::fromLines (dataFolder().getChildFile ("published-ids.txt").loadFileAsString());
    int checked = 0;

    for (const auto& raw : lines)
    {
        const auto line = raw.trim();

        if (line.isEmpty() || line.startsWith ("#"))
            continue;

        ++checked;
        INFO (line);

        if (line.startsWith ("effect:"))
            CHECK (p->getRack().indexOf (line.fromFirstOccurrenceOf (":", false, false)) >= 0);
        else if (line.startsWith ("param:"))
            CHECK (p->apvts.getParameter (line.fromFirstOccurrenceOf (":", false, false)) != nullptr);
        else if (line.startsWith ("mode:"))
        {
            const auto rest = line.fromFirstOccurrenceOf (":", false, false);
            const auto index = p->getRack().indexOf (rest.upToFirstOccurrenceOf (":", false, false));
            REQUIRE (index >= 0);
            const auto name = rest.fromFirstOccurrenceOf (":", false, false);
            bool found = false;

            for (const auto& mode : p->getRack().getModules()[(size_t) index]->getInfo().modes)
                found = found || mode.name == name;

            CHECK (found);
        }
        else if (line.startsWith ("retired-mode:"))
        {
            // Mode retiré par une spec (ex. v13 P2 : Chorus Lush -> Ensemble) : un ancien preset (format 2) qui le
            // nomme doit se charger sur son remplaçant, par la migration du format.
            const auto rest = line.fromFirstOccurrenceOf (":", false, false);
            const auto effectId = rest.upToFirstOccurrenceOf (":", false, false);
            const auto oldName = rest.fromFirstOccurrenceOf (":", false, false).upToFirstOccurrenceOf ("->", false, false);
            const auto newName = rest.fromFirstOccurrenceOf ("->", false, false);
            const auto index = p->getRack().indexOf (effectId);
            REQUIRE (index >= 0);
            const auto& info = p->getRack().getModules()[(size_t) index]->getInfo();
            int expected = -1;

            for (size_t m = 0; m < info.modes.size(); ++m)
                if (info.modes[m].name == newName)
                    expected = (int) m;

            REQUIRE (expected >= 0);

            juce::XmlElement xml ("ChrysalisPreset");
            xml.setAttribute ("formatVersion", 2);
            auto* effect = xml.createNewChildElement ("Effect");
            effect->setAttribute ("id", effectId);
            effect->setAttribute ("on", 1);
            effect->setAttribute ("mode", oldName);
            PresetFormat::Loaded loaded;
            REQUIRE (PresetFormat::read (xml, p->apvts, p->getRack(), loaded));
            float mode = -1.0f;

            for (const auto& [id, value] : loaded.preset.values)
                if (id == info.modeParamId)
                    mode = value;

            CHECK (juce::roundToInt (mode) == expected);
        }
    }

    CHECK (checked > 100);
}

// Écrit la liste des identifiants actuels (à lancer une fois quand on publie de nouveaux identifiants) :
//   Tests.exe "[.ids-write]"
TEST_CASE ("Écrire la liste des identifiants publiés", "[.ids-write]")
{
    auto p = makeProcessor();
    juce::StringArray lines { "# Identifiants publiés (brief v12 §7.4) : ne jamais en retirer ni en renommer une ligne." };

    // Les modes retirés (avec leur remplaçant, migrés par le format des presets) sont gardés tels quels.
    for (const auto& line : juce::StringArray::fromLines (dataFolder().getChildFile ("published-ids.txt").loadFileAsString()))
        if (line.startsWith ("retired-"))
            lines.add (line);

    for (const auto& module : p->getRack().getModules())
    {
        const auto& info = module->getInfo();
        lines.add ("effect:" + info.id);

        for (const auto& mode : info.modes)
            lines.add ("mode:" + info.id + ":" + mode.name);
    }

    for (auto* parameter : p->getParameters())
        if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (parameter))
            lines.add ("param:" + ranged->getParameterID());

    dataFolder().getChildFile ("published-ids.txt").replaceWithText (lines.joinIntoString ("\n") + "\n");
}
