#pragma once

#include "Params.h"

#include <vector>

// Presets d'usine (brief §8) : utiles et distincts, aucun hasard. Un preset liste seulement ce qu'il change ; tout le
// reste revient à la valeur par défaut (FX LEVEL à 0 : branche silencieuse). OUTPUT reste à 0 dB.
// Dosage (0.3.0, audit des presets) : le fader suit une loi en carré (50 % = -12 dB), donc l'effet principal est entre
// 60 et 75 % et une couche secondaire entre 28 et 45 % (en dessous de ~25 %, -24 dB, elle ne s'entend plus dans un mix).
// Les 15 premiers gardent leur rang (projets existants), les nouveaux sont ajoutés à la suite.
namespace Presets
{
    struct Preset
    {
        const char* name;
        std::vector<std::pair<juce::String, double>> values;  // id du paramètre -> valeur réelle (mode = index)
    };

    inline const std::vector<Preset>& factory()
    {
        using namespace Params;

        static const std::vector<Preset> presets {
            { "Init", {} },
            { "Quiet Space", {
                { "reverb_mode", 0 }, { "reverb_decay", 45 }, { "reverb_level", 62 },
                { "slap_mode", 0 }, { "slap_time", 75 }, { "slap_level", 35 }, { "duck", 30 } } },
            { "Natural Plate", {
                { "reverb_mode", 1 }, { "reverb_decay", 50 }, { "reverb_level", 70 }, { "duck", 35 }, { "comp", 15 } } },
            { "Wide Hall", {  // grande salle large : la traîne s'ouvre dans les silences (DUCK), la largeur vient de WIDTH et du Doubler
                { "reverb_mode", 2 }, { "reverb_decay", 78 }, { "reverb_level", 72 },
                { "doubler_mode", 1 }, { "doubler_width", 100 }, { "doubler_level", 40 },
                { "duck", 40 }, { "width", 150 }, { "comp", 15 } } },
            { "Airy Shimmer", {  // le Delay doit être audible pour que REV nourrisse la réverb (envoi pris après son fader)
                { "reverb_mode", 3 }, { "reverb_decay", 60 }, { "reverb_level", 62 },
                { "delay_mode", 1 }, { "delay_division", 0 }, { "delay_feedback", 45 }, { "delay_level", 38 },
                { "delay_reverb", 60 }, { "duck", 55 }, { "width", 140 } } },
            { "Vintage Slap", {
                { "slap_mode", 2 }, { "slap_time", 115 }, { "slap_level", 66 },
                { "color_mode", 0 }, { "color_character", 40 }, { "color_level", 32 },
                { "reverb_mode", 0 }, { "reverb_decay", 25 }, { "reverb_level", 32 }, { "duck", 15 }, { "comp", 20 } } },
            { "Tape Slap Room", {
                { "slap_mode", 1 }, { "slap_time", 95 }, { "slap_level", 64 },
                { "reverb_mode", 0 }, { "reverb_decay", 40 }, { "reverb_level", 48 }, { "duck", 30 } } },
            { "Ping Pong Eighths", {  // croches (1/8), comme son nom
                { "delay_mode", 2 }, { "delay_division", 2 }, { "delay_feedback", 40 }, { "delay_level", 62 },
                { "reverb_mode", 1 }, { "reverb_decay", 35 }, { "reverb_level", 40 }, { "delay_reverb", 35 },
                { "duck", 45 }, { "duck_speed", 1 } } },
            { "Wide Doubler", {
                { "doubler_mode", 1 }, { "doubler_width", 100 }, { "doubler_level", 66 },
                { "reverb_mode", 0 }, { "reverb_decay", 25 }, { "reverb_level", 30 }, { "duck", 20 }, { "width", 115 } } },
            { "Character Doubler", {
                { "doubler_mode", 2 }, { "doubler_width", 70 }, { "doubler_level", 65 },
                { "mod_mode", 0 }, { "mod_speed", 20 }, { "mod_level", 30 },
                { "color_mode", 0 }, { "color_character", 35 }, { "color_level", 22 } } },
            { "Octave Down", {
                { "pitch_mode", 0 }, { "pitch_formant", 5 }, { "pitch_level", 55 },
                { "reverb_mode", 1 }, { "reverb_decay", 30 }, { "reverb_level", 30 }, { "duck", 30 } } },
            { "Octave Up Air", {
                { "pitch_mode", 1 }, { "pitch_formant", -5 }, { "pitch_level", 45 },
                { "reverb_mode", 2 }, { "reverb_decay", 55 }, { "reverb_level", 50 }, { "duck", 45 } } },
            { "Octave Stack", {
                { "pitch_mode", 2 }, { "pitch_formant", 0 }, { "pitch_level", 50 },
                { "doubler_mode", 0 }, { "doubler_width", 60 }, { "doubler_level", 45 },
                { "reverb_mode", 1 }, { "reverb_decay", 35 }, { "reverb_level", 35 }, { "duck", 35 }, { "comp", 20 } } },
            { "Telephone", {  // en parallèle, il faut un filtrage aussi fort que la voix ; en insert : vrai téléphone
                { "color_mode", 2 }, { "color_character", 50 }, { "color_level", 80 },
                { "slap_mode", 0 }, { "slap_time", 80 }, { "slap_level", 30 }, { "duck", 0 } } },
            { "Lo-Fi Ambience", {
                { "color_mode", 3 }, { "color_character", 60 }, { "color_level", 55 },
                { "reverb_mode", 0 }, { "reverb_decay", 55 }, { "reverb_level", 50 },
                { "mod_mode", 0 }, { "mod_speed", 15 }, { "mod_level", 30 }, { "duck", 35 }, { "comp", 35 }, { "width", 80 } } },

            // 0.3.0
            { "Arena Tail", {  // traîne massive qui n'existe que dans les silences (DUCK 70)
                { "reverb_mode", 2 }, { "reverb_decay", 95 }, { "reverb_level", 75 },
                { "delay_mode", 1 }, { "delay_division", 0 }, { "delay_feedback", 50 }, { "delay_level", 40 }, { "delay_reverb", 70 },
                { "duck", 70 }, { "width", 160 }, { "comp", 30 } } },
            { "Vocal Throw", {  // Delay à 0 : c'est THROW (maintenu ou automatisé sur les derniers mots) qui le fait jouer
                { "delay_mode", 2 }, { "delay_division", 0 }, { "delay_feedback", 50 }, { "delay_level", 0 }, { "delay_reverb", 40 },
                { "reverb_mode", 1 }, { "reverb_decay", 40 }, { "reverb_level", 40 }, { "duck", 30 } } },
            { "Ping Pong Bloom", {  // les échos se fondent dans la salle
                { "delay_mode", 2 }, { "delay_division", 0 }, { "delay_feedback", 55 }, { "delay_level", 55 }, { "delay_reverb", 70 },
                { "reverb_mode", 2 }, { "reverb_decay", 65 }, { "reverb_level", 45 }, { "duck", 50 } } },
            { "Slap Plate", {
                { "slap_mode", 0 }, { "slap_time", 100 }, { "slap_level", 55 },
                { "reverb_mode", 1 }, { "reverb_decay", 45 }, { "reverb_level", 60 }, { "duck", 30 } } },
            { "Double Track", {  // épaississement serré au centre (l'inverse de Wide Doubler)
                { "doubler_mode", 0 }, { "doubler_width", 35 }, { "doubler_level", 60 }, { "duck", 0 } } },
            { "Wide Chorus", {
                { "mod_mode", 0 }, { "mod_speed", 25 }, { "mod_level", 45 },
                { "doubler_mode", 1 }, { "doubler_width", 70 }, { "doubler_level", 30 }, { "width", 130 } } },
            { "Octave Halo", {  // octaves en couche + grande salle (le Shimmer, lui, transpose dans la réverb)
                { "pitch_mode", 2 }, { "pitch_formant", -3 }, { "pitch_level", 30 },
                { "reverb_mode", 2 }, { "reverb_decay", 85 }, { "reverb_level", 65 },
                { "doubler_mode", 1 }, { "doubler_level", 25 }, { "duck", 60 }, { "width", 150 } } },
            { "Lo-Fi Echo", {  // texture : le Lo-Fi s'ajoute aux échos (modules en parallèle), il ne les traite pas
                { "slap_mode", 2 }, { "slap_time", 180 }, { "slap_level", 60 },
                { "delay_mode", 0 }, { "delay_division", 2 }, { "delay_feedback", 45 }, { "delay_level", 35 },
                { "color_mode", 3 }, { "color_character", 55 }, { "color_level", 35 }, { "comp", 30 }, { "width", 70 } } },
        };

        return presets;
    }

    // Catégories du menu des presets (0.4.0), dans l'ordre d'affichage. Init reste à part, en tête.
    inline const juce::StringArray& categories()
    {
        static const juce::StringArray names { "Space", "Slap", "Echo", "Double", "Pitch", "Color" };
        return names;
    }

    inline juce::String categoryOf (const juce::String& presetName)
    {
        static const std::vector<std::pair<const char*, const char*>> table {
            { "Quiet Space", "Space" }, { "Natural Plate", "Space" }, { "Wide Hall", "Space" }, { "Airy Shimmer", "Space" },
            { "Arena Tail", "Space" },
            { "Vintage Slap", "Slap" }, { "Tape Slap Room", "Slap" }, { "Slap Plate", "Slap" },
            { "Ping Pong Eighths", "Echo" }, { "Vocal Throw", "Echo" }, { "Ping Pong Bloom", "Echo" }, { "Lo-Fi Echo", "Echo" },
            { "Wide Doubler", "Double" }, { "Character Doubler", "Double" }, { "Double Track", "Double" }, { "Wide Chorus", "Double" },
            { "Octave Down", "Pitch" }, { "Octave Up Air", "Pitch" }, { "Octave Stack", "Pitch" }, { "Octave Halo", "Pitch" },
            { "Telephone", "Color" }, { "Lo-Fi Ambience", "Color" },
        };

        for (const auto& [name, category] : table)
            if (presetName == name)
                return category;

        return {};
    }

    // Écrit un preset dans les paramètres de l'hôte (message thread). Les paramètres absents reviennent au défaut.
    inline void apply (juce::AudioProcessorValueTreeState& apvts, const Preset& preset)
    {
        for (auto* p : apvts.processor.getParameters())
        {
            auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (p);

            // BYPASS est un état de séance (comme le bouton de l'hôte) : un preset ne le change jamais.
            if (ranged == nullptr || ranged->getParameterID() == Params::bypassId)
                continue;

            auto value = ranged->getDefaultValue();

            for (const auto& [id, real] : preset.values)
                if (id == ranged->getParameterID())
                    value = ranged->convertTo0to1 ((float) real);

            ranged->beginChangeGesture();
            ranged->setValueNotifyingHost (value);
            ranged->endChangeGesture();
        }
    }
}
