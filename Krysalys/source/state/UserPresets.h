#pragma once

#include "Presets.h"

#include <juce_audio_processors/juce_audio_processors.h>

class Rack;

// Presets utilisateur (brief v12 §7) : un fichier texte (XML) par preset, dans un dossier de l'utilisateur qui
// survit aux mises à jour et réinstallations :
//   %APPDATA%\MOMENTUM\Chrysalis\Presets\User\<catégorie>\<nom>.chrysalispreset
// Format versionné (formatVersion), identifiants stables (effets, modes par leur nom, paramètres), valeurs en unités
// réelles. Ce qu'une version ne connaît pas (effet ou paramètre d'une version plus récente) est ignoré au chargement
// et conservé tel quel si le fichier est réécrit. Écriture sûre (fichier temporaire puis renommage, copie .bak).
// Thread GUI uniquement (jamais le thread audio).
namespace PresetFormat
{
    inline constexpr int currentVersion = 6;  // 2 : description d'une ligne (v15), facultative ; 3 : Chorus v13 P2 ; 4 : Phaser P3 ; 5 : Flanger P4 ; 6 : Delay P5
    inline const juce::String fileExtension { ".chrysalispreset" };
    inline const juce::String packExtension { ".chrysalispack" };

    // Ce qu'un preset contient en plus des paramètres : effets affichés (v12 §7.3).
    struct Loaded
    {
        FactoryPreset preset;            // nom, chaîne, valeurs réelles, étiquette (catégorie)
        juce::StringArray visible;       // effets affichés
        juce::StringArray unknownEffects;  // effets que cette version ne connaît pas (signalés, ignorés)
    };

    // État courant -> XML. previous : le fichier d'origine, dont on garde ce qu'on ne connaît pas.
    std::unique_ptr<juce::XmlElement> capture (const juce::AudioProcessorValueTreeState& apvts, const Rack& rack,
                                               const juce::StringArray& visibleIds, const juce::XmlElement* previous);

    // XML (toute version connue) -> preset prêt à charger. Faux si ce n'est pas un preset Chrysalis.
    bool read (const juce::XmlElement& xml, const juce::AudioProcessorValueTreeState& apvts, const Rack& rack, Loaded& out);

    // Migrations : amène un XML d'une version antérieure au format courant (écrites une fois pour toutes).
    void migrate (juce::XmlElement& xml);
}

class UserPresetLibrary
{
public:
    struct Entry
    {
        juce::File file;
        juce::String name, category, author, uuid;
        juce::String description;  // format 2 (v15) ; vide pour les fichiers plus anciens
        juce::StringArray tags;
        bool favorite = false;
        juce::Time created, modified;
    };

    enum class SaveResult { saved, nameExists, failed };

    // root : dossier « Presets » (User, Backup et Trash dedans).
    explicit UserPresetLibrary (juce::File root = defaultRoot());

    static juce::File defaultRoot();
    juce::File getRoot() const { return root; }
    juce::File getUserFolder() const { return root.getChildFile ("User"); }

    // Relit le dossier (en-têtes seulement). Fichiers illisibles : ignorés, listés dans getProblems().
    void scan();
    const std::vector<Entry>& getEntries() const noexcept { return entries; }
    const juce::StringArray& getProblems() const noexcept { return problems; }
    const Entry* find (const juce::String& name) const;

    // Enregistre l'état courant. Jamais d'écrasement silencieux : nameExists si le nom est pris et overwrite faux.
    // En écrasant, l'ancienne version est gardée en .bak et ce qu'elle contient d'inconnu est conservé.
    SaveResult save (const juce::String& name, const juce::String& category, const juce::StringArray& tags,
                     const juce::AudioProcessorValueTreeState& apvts, const Rack& rack, const juce::StringArray& visibleIds,
                     bool overwrite);

    bool load (const Entry& entry, const juce::AudioProcessorValueTreeState& apvts, const Rack& rack,
               PresetFormat::Loaded& out) const;

    bool rename (const Entry& entry, const juce::String& newName);
    bool duplicate (const Entry& entry);
    bool setFavorite (const Entry& entry, bool favorite);

    // Supprime (vers Presets\Trash) ; restoreLastDeleted le remet en place (« annuler »).
    bool remove (const Entry& entry);
    bool restoreLastDeleted();

    // Export d'un ou plusieurs presets en un seul fichier ; import d'un preset ou d'un pack.
    // keepBoth : un preset de même uuid déjà présent est gardé et l'importé reçoit un nouveau nom et uuid ;
    // sinon il est remplacé. Renvoie le nombre de presets importés.
    bool exportPack (const std::vector<Entry>& toExport, const juce::File& destination) const;
    int import (const juce::File& file, bool keepBoth);

    // Presets du fichier dont l'uuid existe déjà dans la bibliothèque (à demander avant d'importer).
    int countDuplicates (const juce::File& file);

    // Copie de sécurité de toute la bibliothèque au premier lancement de chaque version (5 gardées).
    void backupIfNewVersion (const juce::String& version);

private:
    static bool writeSafely (const juce::XmlElement& xml, const juce::File& target);
    juce::File fileFor (const juce::String& category, const juce::String& name) const;
    juce::String uniqueName (const juce::String& base) const;
    bool importOne (const juce::XmlElement& preset, bool keepBoth);

    juce::File root;
    std::vector<Entry> entries;
    juce::StringArray problems;
    juce::File lastDeleted, lastDeletedFrom;
};
