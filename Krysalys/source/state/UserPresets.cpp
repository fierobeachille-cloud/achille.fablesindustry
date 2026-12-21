#include "UserPresets.h"

#include "../PluginProcessor.h"

namespace
{
    const juce::Identifier presetTag { "ChrysalisPreset" };
    const juce::Identifier packTag { "ChrysalisPack" };

    // Attributs que capture() et save() écrivent eux-mêmes (les autres sont conservés tels quels).
    const juce::StringArray knownAttributes { "formatVersion", "pluginVersion", "name", "category", "tags", "author",
                                              "created", "modified", "uuid", "favorite" };

    juce::String isoNow() { return juce::Time::getCurrentTime().toISO8601 (true); }

    std::unique_ptr<juce::XmlElement> parseFile (const juce::File& file)
    {
        if (! file.existsAsFile())
            return {};

        // Lecture stricte : un fichier tronqué ou abîmé est refusé (JUCE accepte sinon certains morceaux).
        juce::XmlDocument document (file);
        auto xml = document.getDocumentElement();

        if (document.getLastParseError().isNotEmpty())
            return {};

        return xml;
    }

    UserPresetLibrary::Entry entryFrom (const juce::XmlElement& xml, const juce::File& file)
    {
        UserPresetLibrary::Entry e;
        e.file = file;
        e.name = xml.getStringAttribute ("name", file.getFileNameWithoutExtension());
        e.category = xml.getStringAttribute ("category", "Melody");
        e.author = xml.getStringAttribute ("author");
        e.description = xml.getStringAttribute ("description");
        e.uuid = xml.getStringAttribute ("uuid");
        e.tags = juce::StringArray::fromTokens (xml.getStringAttribute ("tags"), " ", {});
        e.favorite = xml.getBoolAttribute ("favorite");
        e.created = juce::Time::fromISO8601 (xml.getStringAttribute ("created"));
        e.modified = juce::Time::fromISO8601 (xml.getStringAttribute ("modified"));
        return e;
    }
}

//==============================================================================
std::unique_ptr<juce::XmlElement> PresetFormat::capture (const juce::AudioProcessorValueTreeState& apvts, const Rack& rack,
                                                         const juce::StringArray& visibleIds, const juce::XmlElement* previous)
{
    auto xml = std::make_unique<juce::XmlElement> (presetTag);
    const auto& modules = rack.getModules();

    // Ce que l'ancien fichier contenait et que cette version ne connaît pas : attributs d'abord.
    if (previous != nullptr)
        for (int i = 0; i < previous->getNumAttributes(); ++i)
            if (! knownAttributes.contains (previous->getAttributeName (i)))
                xml->setAttribute (previous->getAttributeName (i), previous->getAttributeValue (i));

    xml->setAttribute ("formatVersion", currentVersion);
    xml->setAttribute ("pluginVersion", CHRYSALIS_VERSION);

    // Ordre de la chaîne, par identifiants d'effets.
    juce::StringArray order;

    for (auto index : rack.getOrder())
        order.add (modules[(size_t) index]->getInfo().id);

    xml->createNewChildElement ("Chain")->setAttribute ("order", order.joinIntoString (" "));

    // Dry / Wet global : il fait partie du son (pas Output ni le bypass).
    if (auto* amount = apvts.getParameter (ParamIDs::amount))
    {
        auto* global = xml->createNewChildElement ("Global");
        auto* param = global->createNewChildElement ("Param");
        param->setAttribute ("id", ParamIDs::amount);
        param->setAttribute ("value", amount->convertFrom0to1 (amount->getValue()));
    }

    for (const auto& module : modules)
    {
        const auto& info = module->getInfo();
        const auto prefix = info.id + "_";
        auto* effect = xml->createNewChildElement ("Effect");
        effect->setAttribute ("id", info.id);

        if (auto* on = apvts.getParameter (info.onParamId))
            effect->setAttribute ("on", on->getValue() >= 0.5f ? 1 : 0);

        effect->setAttribute ("visible", visibleIds.contains (info.id) ? 1 : 0);

        // Mode par son nom (stable), jamais par sa place dans la liste.
        if (auto* mode = apvts.getParameter (info.modeParamId); mode != nullptr && ! info.modes.empty())
        {
            const auto index = juce::roundToInt (mode->convertFrom0to1 (mode->getValue()));

            if (juce::isPositiveAndBelow (index, (int) info.modes.size()))
                effect->setAttribute ("mode", info.modes[(size_t) index].name);
        }

        for (auto* parameter : apvts.processor.getParameters())
        {
            auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (parameter);

            if (ranged == nullptr)
                continue;

            const auto id = ranged->getParameterID();

            if (! id.startsWith (prefix) || id == info.onParamId || id == info.modeParamId)
                continue;

            auto* param = effect->createNewChildElement ("Param");
            param->setAttribute ("id", id.substring (prefix.length()));
            param->setAttribute ("value", ranged->convertFrom0to1 (ranged->getValue()));
        }

        // Réglages inconnus de cet effet dans l'ancien fichier (écrits par une version plus récente) : gardés.
        if (previous != nullptr)
            for (auto* old : previous->getChildWithTagNameIterator ("Effect"))
                if (old->getStringAttribute ("id") == info.id)
                    for (auto* oldParam : old->getChildWithTagNameIterator ("Param"))
                        if (effect->getChildByAttribute ("id", oldParam->getStringAttribute ("id")) == nullptr)
                            effect->addChildElement (new juce::XmlElement (*oldParam));
    }

    // Effets inconnus et autres éléments de l'ancien fichier : gardés tels quels.
    if (previous != nullptr)
    {
        for (auto* child : previous->getChildIterator())
        {
            const auto tag = child->getTagName();

            if (tag == "Chain" || tag == "Global")
                continue;

            if (tag == "Effect" && rack.indexOf (child->getStringAttribute ("id")) >= 0)
                continue;

            xml->addChildElement (new juce::XmlElement (*child));
        }
    }

    return xml;
}

void PresetFormat::migrate (juce::XmlElement& xml)
{
    const auto version = xml.getIntAttribute ("formatVersion", 0);

    // Version 0 (fichier sans numéro) : même structure que la version 1.
    if (version < 1)
        xml.setAttribute ("formatVersion", 1);

    // Version 2 (v15) : attribut « description » facultatif (une ligne). Rien à convertir : absent = vide.
    if (xml.getIntAttribute ("formatVersion") < 2)
        xml.setAttribute ("formatVersion", 2);

    // Version 3 (v13 P2) : Chorus en 3 modes. Lush -> Ensemble, Hyper Fast -> Wide ; la macro Wide (50 % = neutre)
    // devient Amount (100 % = réglages Advanced) ; Spread devient Width ; le nombre de voix suit le mode.
    if (xml.getIntAttribute ("formatVersion") < 3)
    {
        for (auto* effect : xml.getChildWithTagNameIterator ("Effect"))
        {
            if (effect->getStringAttribute ("id") != "chorus")
                continue;

            auto mode = effect->getStringAttribute ("mode", "Classic");

            if (mode == "Lush")
                mode = "Ensemble";
            else if (mode == "Hyper Fast")
                mode = "Wide";

            if (effect->hasAttribute ("mode"))
                effect->setAttribute ("mode", mode);

            for (auto* param : effect->getChildWithTagNameIterator ("Param"))
            {
                const auto id = param->getStringAttribute ("id");

                if (id == "macro")
                    param->setAttribute ("value", juce::jmin (100.0, 2.0 * param->getDoubleAttribute ("value", 50.0)));
                else if (id == "spread")
                    param->setAttribute ("id", "width");
            }

            const auto voices = mode == "Ensemble" ? 2 : mode == "Wide" ? 1 : 0;

            if (auto* old = effect->getChildByAttribute ("id", "voices"))
                old->setAttribute ("value", voices);
            else if (auto* param = effect->createNewChildElement ("Param"))
                param->setAttribute ("id", "voices"), param->setAttribute ("value", voices);
        }

        xml.setAttribute ("formatVersion", 3);
    }

    // Version 4 (v13 P3) : Phaser en 3 modes (table du brief P7). Soft -> Liquid, Deep -> Resonant, Glass -> Liquid ; la macro Sweep
    // (50 % = neutre) devient Amount (100 % = réglages Advanced).
    if (xml.getIntAttribute ("formatVersion") < 4)
    {
        for (auto* effect : xml.getChildWithTagNameIterator ("Effect"))
        {
            if (effect->getStringAttribute ("id") != "phaser")
                continue;

            const auto mode = effect->getStringAttribute ("mode");

            if (mode == "Soft" || mode == "Glass")
                effect->setAttribute ("mode", "Liquid");
            else if (mode == "Deep")
                effect->setAttribute ("mode", "Resonant");

            for (auto* param : effect->getChildWithTagNameIterator ("Param"))
                if (param->getStringAttribute ("id") == "macro")
                    param->setAttribute ("value", juce::jmin (100.0, 2.0 * param->getDoubleAttribute ("value", 50.0)));
        }

        xml.setAttribute ("formatVersion", 4);
    }

    // Version 5 (v13 P4) : Flanger en 3 modes (table du brief P7). Classic et Subtle -> Smooth, Jet -> Vortex,
    // Extreme -> Metallic ; la macro Jet (50 % = neutre) devient Amount ; Stereo passe des degrés aux %.
    if (xml.getIntAttribute ("formatVersion") < 5)
    {
        for (auto* effect : xml.getChildWithTagNameIterator ("Effect"))
        {
            if (effect->getStringAttribute ("id") != "flanger")
                continue;

            const auto mode = effect->getStringAttribute ("mode");

            if (mode == "Classic" || mode == "Subtle")
                effect->setAttribute ("mode", "Smooth");
            else if (mode == "Jet")
                effect->setAttribute ("mode", "Vortex");
            else if (mode == "Extreme")
                effect->setAttribute ("mode", "Metallic");

            for (auto* param : effect->getChildWithTagNameIterator ("Param"))
            {
                const auto id = param->getStringAttribute ("id");

                if (id == "macro")
                    param->setAttribute ("value", juce::jmin (100.0, 2.0 * param->getDoubleAttribute ("value", 50.0)));
                else if (id == "stereo")
                    param->setAttribute ("value", juce::jlimit (0.0, 100.0, param->getDoubleAttribute ("value", 90.0) / 1.8));
            }
        }

        xml.setAttribute ("formatVersion", 5);
    }

    // Version 6 (v13 P5) : Delay Clean / Vintage (table du brief P7). Digital -> Clean, Analog / Tape / Dub -> Vintage,
    // Ping-Pong -> Clean + Ping Pong (Dub garde son Ping Pong) ; ancien choix Ping-Pong -> état spatial ; macro Repeats ->
    // Amount ; division + 1 (1/32 en tête), 2 mesures -> 1/1, Free -> 1/4 ; Duck > 0 allume le Ducking.
    if (xml.getIntAttribute ("formatVersion") < 6)
    {
        for (auto* effect : xml.getChildWithTagNameIterator ("Effect"))
        {
            if (effect->getStringAttribute ("id") != "delay")
                continue;

            const auto mode = effect->getStringAttribute ("mode");
            bool pingPong = mode == "Ping-Pong" || mode == "Dub";

            if (mode == "Digital" || mode == "Ping-Pong")
                effect->setAttribute ("mode", "Clean");
            else if (mode == "Analog" || mode == "Tape" || mode == "Dub")
                effect->setAttribute ("mode", "Vintage");

            bool ducking = false;

            for (auto* param : effect->getChildWithTagNameIterator ("Param"))
            {
                const auto id = param->getStringAttribute ("id");
                const auto value = param->getDoubleAttribute ("value");

                if (id == "macro")
                    param->setAttribute ("value", juce::jmin (100.0, 2.0 * param->getDoubleAttribute ("value", 50.0)));
                else if (id == "division")
                    param->setAttribute ("value", value >= 5.5 ? 3 : juce::jmin (5, juce::roundToInt (value) + 1));
                else if (id == "stereo")
                    pingPong = pingPong || value >= 0.5;
                else if (id == "duck")
                    ducking = value > 0.05;
            }

            auto setParam = [effect] (const char* id, double value)
            {
                auto* param = effect->getChildByAttribute ("id", id);

                if (param == nullptr)
                {
                    param = effect->createNewChildElement ("Param");
                    param->setAttribute ("id", id);
                }

                param->setAttribute ("value", value);
            };

            if (pingPong)
                setParam ("space", 2.0);

            if (ducking)
                setParam ("ducking", 1.0);
        }

        xml.setAttribute ("formatVersion", 6);
    }

    // Les migrations suivantes s'ajoutent ici, une par version (renommage d'identifiants, conversions d'unités...).
}

bool PresetFormat::read (const juce::XmlElement& source, const juce::AudioProcessorValueTreeState& apvts, const Rack& rack, Loaded& out)
{
    if (! source.hasTagName (presetTag))
        return false;

    juce::XmlElement xml (source);
    migrate (xml);

    out = {};
    out.preset.name = xml.getStringAttribute ("name");
    out.preset.tag = xml.getStringAttribute ("category", "Melody");

    if (auto* chain = xml.getChildByName ("Chain"))
        for (const auto& id : juce::StringArray::fromTokens (chain->getStringAttribute ("order"), " ", {}))
            if (rack.indexOf (id) >= 0)
                out.preset.chain.add (id);

    auto addValue = [&] (const juce::String& id, double value)
    {
        if (apvts.getParameter (id) != nullptr)
            out.preset.values.push_back ({ id, (float) value });
    };

    if (auto* global = xml.getChildByName ("Global"))
        for (auto* param : global->getChildWithTagNameIterator ("Param"))
            if (param->getStringAttribute ("id") == ParamIDs::amount)
                addValue (ParamIDs::amount, param->getDoubleAttribute ("value", 100.0));

    for (auto* effect : xml.getChildWithTagNameIterator ("Effect"))
    {
        const auto id = effect->getStringAttribute ("id");
        const auto index = rack.indexOf (id);

        if (index < 0)
        {
            out.unknownEffects.add (id);
            continue;
        }

        const auto& info = rack.getModules()[(size_t) index]->getInfo();
        addValue (info.onParamId, effect->getIntAttribute ("on", 0));

        if (effect->getBoolAttribute ("visible", effect->getIntAttribute ("on", 0) != 0))
            out.visible.add (id);

        const auto modeName = effect->getStringAttribute ("mode");

        for (size_t m = 0; m < info.modes.size(); ++m)
            if (info.modes[m].name == modeName)
                addValue (info.modeParamId, (double) m);

        for (auto* param : effect->getChildWithTagNameIterator ("Param"))
            addValue (id + "_" + param->getStringAttribute ("id"), param->getDoubleAttribute ("value"));
    }

    return true;
}

//==============================================================================
UserPresetLibrary::UserPresetLibrary (juce::File rootFolder) : root (std::move (rootFolder))
{
}

juce::File UserPresetLibrary::defaultRoot()
{
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("MOMENTUM/Chrysalis/Presets");
}

void UserPresetLibrary::scan()
{
    entries.clear();
    problems.clear();

    for (const auto& item : juce::RangedDirectoryIterator (getUserFolder(), true, "*" + PresetFormat::fileExtension))
    {
        const auto file = item.getFile();
        const auto xml = parseFile (file);

        // Un preset valide décrit au moins un effet (un fichier tronqué n'en a plus).
        if (xml == nullptr || ! xml->hasTagName (presetTag) || xml->getChildByName ("Effect") == nullptr)
        {
            problems.add (file.getFileName());
            continue;
        }

        entries.push_back (entryFrom (*xml, file));
    }

    // Favoris d'abord, puis par nom.
    std::sort (entries.begin(), entries.end(), [] (const Entry& a, const Entry& b)
    {
        if (a.favorite != b.favorite)
            return a.favorite;

        return a.name.compareNatural (b.name) < 0;
    });
}

const UserPresetLibrary::Entry* UserPresetLibrary::find (const juce::String& name) const
{
    for (const auto& e : entries)
        if (e.name.equalsIgnoreCase (name))
            return &e;

    return nullptr;
}

juce::File UserPresetLibrary::fileFor (const juce::String& category, const juce::String& name) const
{
    const auto folder = juce::File::createLegalFileName (category.isEmpty() ? juce::String ("Melody") : category);
    auto fileName = juce::File::createLegalFileName (name).trim();

    if (fileName.isEmpty())
        fileName = "Preset";

    return getUserFolder().getChildFile (folder).getChildFile (fileName + PresetFormat::fileExtension);
}

juce::String UserPresetLibrary::uniqueName (const juce::String& base) const
{
    if (find (base) == nullptr)
        return base;

    for (int i = 2;; ++i)
        if (const auto candidate = base + " " + juce::String (i); find (candidate) == nullptr)
            return candidate;
}

bool UserPresetLibrary::writeSafely (const juce::XmlElement& xml, const juce::File& target)
{
    if (! target.getParentDirectory().createDirectory())
        return false;

    // L'ancienne version est gardée à côté (.bak) ; le nouveau fichier est écrit à part puis mis en place d'un coup.
    if (target.existsAsFile())
        target.copyFileTo (juce::File (target.getFullPathName() + ".bak"));

    juce::TemporaryFile temp (target);

    if (! xml.writeTo (temp.getFile()))
        return false;

    return temp.overwriteTargetFileWithTemporary();
}

UserPresetLibrary::SaveResult UserPresetLibrary::save (const juce::String& name, const juce::String& category,
                                                       const juce::StringArray& tags, const juce::AudioProcessorValueTreeState& apvts,
                                                       const Rack& rack, const juce::StringArray& visibleIds, bool overwrite)
{
    if (name.trim().isEmpty())
        return SaveResult::failed;

    const auto* existing = find (name.trim());

    if (existing != nullptr && ! overwrite)
        return SaveResult::nameExists;

    std::unique_ptr<juce::XmlElement> previous;
    juce::File oldFile;

    if (existing != nullptr)
    {
        previous = parseFile (existing->file);
        oldFile = existing->file;
    }

    auto xml = PresetFormat::capture (apvts, rack, visibleIds, previous.get());
    xml->setAttribute ("name", name.trim());
    xml->setAttribute ("category", category);
    xml->setAttribute ("tags", tags.joinIntoString (" "));
    xml->setAttribute ("author", previous != nullptr ? previous->getStringAttribute ("author") : juce::SystemStats::getFullUserName());
    xml->setAttribute ("created", previous != nullptr ? previous->getStringAttribute ("created", isoNow()) : isoNow());
    xml->setAttribute ("modified", isoNow());
    xml->setAttribute ("uuid", previous != nullptr ? previous->getStringAttribute ("uuid", juce::Uuid().toString()) : juce::Uuid().toString());
    xml->setAttribute ("favorite", previous != nullptr && previous->getBoolAttribute ("favorite") ? 1 : 0);

    const auto target = fileFor (category, name.trim());

    if (! writeSafely (*xml, target))
        return SaveResult::failed;

    // Catégorie changée : l'ancien fichier est retiré (sa copie .bak reste).
    if (oldFile.existsAsFile() && oldFile != target)
    {
        oldFile.copyFileTo (juce::File (oldFile.getFullPathName() + ".bak"));
        oldFile.deleteFile();
    }

    scan();
    return SaveResult::saved;
}

bool UserPresetLibrary::load (const Entry& entry, const juce::AudioProcessorValueTreeState& apvts, const Rack& rack,
                              PresetFormat::Loaded& out) const
{
    const auto xml = parseFile (entry.file);
    return xml != nullptr && PresetFormat::read (*xml, apvts, rack, out);
}

bool UserPresetLibrary::rename (const Entry& entry, const juce::String& newName)
{
    const auto clean = newName.trim();
    auto xml = parseFile (entry.file);

    if (xml == nullptr || clean.isEmpty())
        return false;

    if (const auto* other = find (clean); other != nullptr && other->file != entry.file)
        return false;

    xml->setAttribute ("name", clean);
    xml->setAttribute ("modified", isoNow());
    const auto target = fileFor (entry.category, clean);

    if (! writeSafely (*xml, target))
        return false;

    if (target != entry.file)
        entry.file.deleteFile();

    scan();
    return true;
}

bool UserPresetLibrary::duplicate (const Entry& entry)
{
    auto xml = parseFile (entry.file);

    if (xml == nullptr)
        return false;

    const auto name = uniqueName (entry.name + " copy");
    xml->setAttribute ("name", name);
    xml->setAttribute ("uuid", juce::Uuid().toString());
    xml->setAttribute ("created", isoNow());
    xml->setAttribute ("modified", isoNow());
    xml->setAttribute ("favorite", 0);
    const auto ok = writeSafely (*xml, fileFor (entry.category, name));
    scan();
    return ok;
}

bool UserPresetLibrary::setFavorite (const Entry& entry, bool favorite)
{
    auto xml = parseFile (entry.file);

    if (xml == nullptr)
        return false;

    xml->setAttribute ("favorite", favorite ? 1 : 0);
    const auto ok = writeSafely (*xml, entry.file);
    scan();
    return ok;
}

bool UserPresetLibrary::remove (const Entry& entry)
{
    const auto trash = root.getChildFile ("Trash");

    if (! trash.createDirectory())
        return false;

    const auto destination = trash.getNonexistentChildFile (entry.file.getFileNameWithoutExtension(), PresetFormat::fileExtension, false);

    if (! entry.file.moveFileTo (destination))
        return false;

    lastDeleted = destination;
    lastDeletedFrom = entry.file;
    scan();
    return true;
}

bool UserPresetLibrary::restoreLastDeleted()
{
    if (! lastDeleted.existsAsFile() || lastDeletedFrom.existsAsFile())
        return false;

    lastDeletedFrom.getParentDirectory().createDirectory();
    const auto ok = lastDeleted.moveFileTo (lastDeletedFrom);
    lastDeleted = juce::File();
    scan();
    return ok;
}

bool UserPresetLibrary::exportPack (const std::vector<Entry>& toExport, const juce::File& destination) const
{
    juce::XmlElement pack (packTag);
    pack.setAttribute ("formatVersion", PresetFormat::currentVersion);
    pack.setAttribute ("pluginVersion", CHRYSALIS_VERSION);

    for (const auto& entry : toExport)
        if (auto xml = parseFile (entry.file))
            pack.addChildElement (xml.release());

    return writeSafely (pack, destination);
}

bool UserPresetLibrary::importOne (const juce::XmlElement& source, bool keepBoth)
{
    if (! source.hasTagName (presetTag))
        return false;

    juce::XmlElement xml (source);
    PresetFormat::migrate (xml);

    auto uuid = xml.getStringAttribute ("uuid");
    auto name = xml.getStringAttribute ("name", "Imported").trim();
    const auto category = xml.getStringAttribute ("category", "Melody");

    const Entry* sameUuid = nullptr;

    for (const auto& e : entries)
        if (uuid.isNotEmpty() && e.uuid == uuid)
            sameUuid = &e;

    if (sameUuid != nullptr && ! keepBoth)
    {
        // Remplace le preset de même uuid (son ancienne version reste en .bak).
        const auto oldFile = sameUuid->file;
        const auto target = fileFor (category, name);

        if (! writeSafely (xml, target))
            return false;

        if (oldFile != target)
            oldFile.deleteFile();

        scan();
        return true;
    }

    if (sameUuid != nullptr || uuid.isEmpty())
        xml.setAttribute ("uuid", juce::Uuid().toString());

    name = uniqueName (name);
    xml.setAttribute ("name", name);

    if (! writeSafely (xml, fileFor (category, name)))
        return false;

    scan();
    return true;
}

int UserPresetLibrary::import (const juce::File& file, bool keepBoth)
{
    const auto xml = parseFile (file);

    if (xml == nullptr)
        return 0;

    scan();

    if (xml->hasTagName (presetTag))
        return importOne (*xml, keepBoth) ? 1 : 0;

    int count = 0;

    if (xml->hasTagName (packTag))
        for (auto* child : xml->getChildWithTagNameIterator (presetTag))
            count += importOne (*child, keepBoth) ? 1 : 0;

    return count;
}

int UserPresetLibrary::countDuplicates (const juce::File& file)
{
    const auto xml = parseFile (file);

    if (xml == nullptr)
        return 0;

    scan();
    juce::StringArray known;

    for (const auto& e : entries)
        known.add (e.uuid);

    auto isDuplicate = [&] (const juce::XmlElement& preset) { return known.contains (preset.getStringAttribute ("uuid")); };

    if (xml->hasTagName (presetTag))
        return isDuplicate (*xml) ? 1 : 0;

    int count = 0;

    for (auto* child : xml->getChildWithTagNameIterator (presetTag))
        count += isDuplicate (*child) ? 1 : 0;

    return count;
}

void UserPresetLibrary::backupIfNewVersion (const juce::String& version)
{
    const auto marker = root.getChildFile ("last-version.txt");

    if (marker.loadFileAsString().trim() == version)
        return;

    const auto user = getUserFolder();

    if (user.isDirectory() && ! user.findChildFiles (juce::File::findFiles, true, "*" + PresetFormat::fileExtension).isEmpty())
    {
        const auto backups = root.getChildFile ("Backup");
        const auto stamp = juce::Time::getCurrentTime().formatted ("%Y-%m-%d_%H%M%S");
        user.copyDirectoryTo (backups.getChildFile (stamp));

        // On garde les 5 plus récentes (noms datés : l'ordre alphabétique est l'ordre chronologique).
        auto folders = backups.findChildFiles (juce::File::findDirectories, false);
        std::sort (folders.begin(), folders.end(), [] (const juce::File& a, const juce::File& b) { return a.getFileName() < b.getFileName(); });

        while (folders.size() > 5)
        {
            folders.getFirst().deleteRecursively();
            folders.remove (0);
        }
    }

    root.createDirectory();
    marker.replaceWithText (version);
}
