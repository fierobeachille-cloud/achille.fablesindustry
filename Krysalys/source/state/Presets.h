#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <functional>
#include <vector>

// Un preset d'usine : la chaîne (modules dans l'ordre du signal) et les réglages qui s'écartent du défaut.
struct FactoryPreset
{
    juce::String name;
    juce::StringArray chain;
    std::vector<std::pair<juce::String, float>> values;  // id du paramètre -> valeur réelle (ms, Hz, %, index...)
    juce::String tag;                                     // "Melody" ou "Bass"
    juce::String category;                                // "FLIP" (v15 : presets qui transforment la mélodie) ou vide
    juce::String description;                             // une ligne, affichée dans le navigateur (FLIP)

    bool isFlip() const noexcept { return category == "FLIP"; }
};

// Propriétés non automatisables rangées dans l'état du plugin (sauvegardées avec le projet,
// suivies par l'undo et l'A/B).
namespace StateIDs
{
    inline const juce::Identifier chain { "chain" };    // ex. "chorus dist"
    inline const juce::Identifier preset { "preset" };  // nom du dernier preset chargé
    inline const juce::Identifier presetSource { "presetSource" };  // "user" pour un preset utilisateur
    inline const juce::Identifier version { "stateVersion" };  // format de l'état (conversion des anciens projets)

    // Par instance (projet), jamais dans un preset :
    inline const juce::Identifier visible { "visible" };  // effets affichés, ex. "chorus phaser eq" (absent = tous)
    inline const juce::Identifier locked { "locked" };    // effets verrouillés pour le dé, ex. "dist"
    inline const juce::Identifier diceMode { "diceMode" }; // type de hasard du dé : "active" ou "all"
}

// Listes d'identifiants de modules rangées dans l'état sous forme de texte (« chorus dist »).
namespace ModuleSets
{
    inline juce::StringArray parse (const juce::var& text)
    {
        return juce::StringArray::fromTokens (text.toString(), " ", {});
    }

    inline juce::String format (const juce::StringArray& ids)
    {
        return ids.joinIntoString (" ");
    }
}

// Presets d'usine : liste et chargement. Thread GUI uniquement.
class PresetManager
{
public:
    explicit PresetManager (juce::AudioProcessorValueTreeState& state);

    int getNumPresets() const noexcept { return (int) presets.size(); }
    const FactoryPreset& getPreset (int index) const { return presets[(size_t) juce::jlimit (0, getNumPresets() - 1, index)]; }
    juce::String getName (int index) const;
    juce::String getTag (int index) const;
    bool isFlip (int index) const;
    juce::String getDescription (int index) const;

    // Flèches et molette (v15) : les presets FLIP d'abord, puis Init, les mélodies et les basses (l'ordre du navigateur).
    // Renvoie l'index du preset à delta crans de current (en boucle).
    int browseStep (int current, int delta) const;

    int getCurrentIndex() const;        // -1 si le nom enregistré n'est plus dans la liste
    juce::String getCurrentName() const;

    // Pose un preset : seuls les paramètres qui changent sont écrits, chacun dans un geste de l'hôte.
    void load (int index);

    // Même chargement pour un preset utilisateur (v12 §7.4) : visibleIds = ses effets affichés.
    void apply (const FactoryPreset& preset, const juce::StringArray* visibleIds);

    bool isUserPreset() const { return apvts.state.getProperty (StateIDs::presetSource).toString() == "user"; }

    // « Modifié » : un réglage (hors Output et bypass) ou l'ordre a changé depuis le chargement ou l'enregistrement.
    void markClean();
    bool isModified() const;

    // Appelé juste avant d'écrire les paramètres d'un preset (journal de diagnostic).
    std::function<void (const juce::String& presetName)> onBeforeLoad;

    // Effets masqués que le preset vient de réafficher (l'interface les signale brièvement).
    std::function<void (const juce::StringArray& moduleIds)> onModulesRevealed;

    // Paramètres hors presets : volume de sortie et bypass global.
    static bool isGlobal (const juce::String& parameterId);

private:
    juce::AudioProcessorValueTreeState& apvts;
    std::vector<FactoryPreset> presets;
    std::vector<float> cleanValues;
    juce::String cleanChain;
};
