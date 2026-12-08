#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>

// Paramètres de l'hôte (identifiants stables : ne jamais les renommer, les projets FL en dépendent).
// Sept modules, même anatomie (brief §1) : <id>_mode, <id>_<petit knob>, <id>_level (FX LEVEL), <id>_on.
// Globaux : duck, duck_speed, width, comp, output, throw, bypass. Delay -> Reverb : delay_reverb (pilule REV du Delay).
// Les noms affichés peuvent changer (0.2.0 : Character de Color -> Drive, Width du Doubler -> Spread), jamais les ids.
// Seule exception, en 0.1.2 (prototype, avant toute diffusion) : delay_tone (High Cut) est devenu delay_feedback.
namespace Params
{
    enum Module { slap = 0, delay, reverb, doubler, mod, color, pitch, numModules };

    struct ModuleSpec
    {
        const char* id;
        const char* name;          // affiché (majuscules)
        const char* knobId;        // suffixe du petit knob
        const char* knobName;      // affiché
        juce::StringArray modes;
        int defaultMode;
        float knobMin, knobMax, knobDefault;
        bool ducked;               // reçoit le ducking (brief §6)
    };

    inline const std::array<ModuleSpec, numModules>& modules()
    {
        static const std::array<ModuleSpec, numModules> specs { {
            { "slap",    "Slap",    "time",      "Time",      { "Clean", "Tape", "Vintage" },                         1, 55.0f, 180.0f, 105.0f, true },
            { "delay",   "Delay",   "feedback",  "Feedback",  { "Mono", "Stereo", "Ping Pong" },                      1, 0.0f, 85.0f, 35.0f, true },
            { "reverb",  "Reverb",  "decay",     "Decay",     { "Room", "Plate", "Hall", "Cloud" },                 1, 0.0f, 100.0f, 45.0f, true },
            { "doubler", "Doubler", "width",     "Spread",    { "Tight", "Wide", "Character" },                       1, 0.0f, 100.0f, 70.0f, false },
            { "mod",     "Mod",     "speed",     "Speed",     { "Chorus", "Flanger", "Phaser" },                      0, 0.0f, 100.0f, 35.0f, false },
            { "color",   "Color",   "character", "Drive",     { "Saturation", "Distortion", "Telephone", "Lo-Fi" },   0, 0.0f, 100.0f, 40.0f, false },
            { "pitch",   "Pitch",   "formant",   "Formant",   { "-12", "+12", "Both" },                               0, -12.0f, 12.0f, 0.0f, false },
        } };

        return specs;
    }

    inline juce::String id (Module m, const char* suffix) { return juce::String (modules()[(size_t) m].id) + "_" + suffix; }
    inline juce::String modeId (Module m)  { return id (m, "mode"); }
    inline juce::String knobId (Module m)  { return id (m, modules()[(size_t) m].knobId); }
    inline juce::String levelId (Module m) { return id (m, "level"); }
    inline juce::String onId (Module m)    { return id (m, "on"); }

    inline constexpr const char* delayDivision = "delay_division";
    inline constexpr const char* delayToReverb = "delay_reverb";
    inline constexpr const char* duck = "duck";
    inline constexpr const char* duckSpeed = "duck_speed";
    inline constexpr const char* throwId = "throw";
    inline constexpr const char* bypassId = "bypass";
    inline constexpr const char* width = "width";
    inline constexpr const char* comp = "comp";
    inline constexpr const char* output = "output";

    inline juce::StringArray divisionNames() { return { "1/4", "1/8D", "1/8", "1/8T", "1/16" }; }
    inline juce::StringArray duckSpeedNames() { return { "Slow", "Fast" }; }

    // FX LEVEL (0..100 %) -> gain : loi en carré (50 % = -12 dB), 0 % = silence exact.
    inline float levelToGain (float percent) noexcept
    {
        const auto v = juce::jlimit (0.0f, 1.0f, percent * 0.01f);
        return v * v;
    }

    // FX LEVEL affiché en dB (100 % = 0 dB, 50 % = -12 dB, 0 % = -inf).
    inline juce::String levelText (float percent)
    {
        if (percent < 0.05f)
            return "-inf dB";

        const auto db = juce::Decibels::gainToDecibels (levelToGain (percent));
        return (db > -0.05f ? juce::String ("0.0") : db > -10.0f ? juce::String (db, 1) : juce::String (juce::roundToInt (db))) + " dB";
    }

    // Petit knob de Slap : TIME en ms (55 à 180, course logarithmique).
    inline float slapTimeMs (float value) noexcept { return juce::jlimit (55.0f, 180.0f, value); }

    // Petits knobs en %, convertis en grandeurs réelles selon le mode (aussi pour l'affichage).
    // FEEDBACK du Delay (0..85 %) : nombre de répétitions. Les aigus des répétitions baissent quand il monte (comme une
    // bande qu'on relit) : peu de répétitions = échos clairs, traîne longue = échos sombres qui ne s'empilent pas.
    inline float delayHighCutHz (float feedbackPercent) noexcept
    {
        return 9000.0f * std::pow (3800.0f / 9000.0f, juce::jlimit (0.0f, 1.0f, feedbackPercent / 85.0f));
    }

    inline float reverbDecaySeconds (int mode, float percent) noexcept
    {
        static constexpr std::array<std::pair<float, float>, 4> range { { { 0.35f, 2.2f }, { 0.8f, 4.5f }, { 1.4f, 7.5f }, { 2.5f, 12.0f } } };
        const auto r = range[(size_t) juce::jlimit (0, 3, mode)];
        return r.first * std::pow (r.second / r.first, juce::jlimit (0.0f, 1.0f, percent * 0.01f));
    }

    inline float modSpeedHz (int mode, float percent) noexcept
    {
        static constexpr std::array<std::pair<float, float>, 3> range { { { 0.08f, 2.4f }, { 0.04f, 1.6f }, { 0.05f, 2.8f } } };
        const auto r = range[(size_t) juce::jlimit (0, 2, mode)];
        return r.first * std::pow (r.second / r.first, juce::jlimit (0.0f, 1.0f, percent * 0.01f));
    }

    inline juce::ParameterID pid (const juce::String& s) { return { s, 1 }; }

    inline juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
    {
        juce::AudioProcessorValueTreeState::ParameterLayout layout;

        auto percentText = [] (float v, int) { return juce::String (juce::roundToInt (v)) + " %"; };

        for (int i = 0; i < numModules; ++i)
        {
            const auto m = (Module) i;
            const auto& s = modules()[(size_t) i];
            const juce::String name (s.name);
            auto group = std::make_unique<juce::AudioProcessorParameterGroup> (s.id, name, " | ");

            group->addChild (std::make_unique<juce::AudioParameterChoice> (pid (modeId (m)), name + " Mode", s.modes, s.defaultMode));

            juce::NormalisableRange<float> knobRange (s.knobMin, s.knobMax, 0.01f);
            std::function<juce::String (float, int)> knobText = percentText;

            if (m == slap)
            {
                knobRange.setSkewForCentre (100.0f);
                knobText = [] (float v, int) { return juce::String (juce::roundToInt (v)) + " ms"; };
            }
            else if (m == pitch)
            {
                knobText = [] (float v, int) { return (v > 0.04f ? "+" : "") + juce::String (v, 1) + " st"; };
            }

            group->addChild (std::make_unique<juce::AudioParameterFloat> (
                pid (knobId (m)), name + " " + s.knobName, knobRange, s.knobDefault,
                juce::AudioParameterFloatAttributes().withStringFromValueFunction (knobText)));

            group->addChild (std::make_unique<juce::AudioParameterFloat> (
                pid (levelId (m)), name + " Level", juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 0.0f,
                juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return levelText (v); })));

            group->addChild (std::make_unique<juce::AudioParameterBool> (pid (onId (m)), name + " On", true));

            if (m == delay)
                group->addChild (std::make_unique<juce::AudioParameterChoice> (pid (delayDivision), "Delay Division", divisionNames(), 1));

            layout.add (std::move (group));
        }

        auto global = std::make_unique<juce::AudioProcessorParameterGroup> ("global", "Global", " | ");
        global->addChild (std::make_unique<juce::AudioParameterFloat> (
            pid (duck), "Duck", juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 30.0f,
            juce::AudioParameterFloatAttributes().withStringFromValueFunction (percentText)));
        global->addChild (std::make_unique<juce::AudioParameterChoice> (pid (duckSpeed), "Duck Speed", duckSpeedNames(), 0));
        global->addChild (std::make_unique<juce::AudioParameterFloat> (
            pid (width), "Width", juce::NormalisableRange<float> (0.0f, 200.0f, 0.1f), 100.0f,
            juce::AudioParameterFloatAttributes().withStringFromValueFunction (percentText)));
        global->addChild (std::make_unique<juce::AudioParameterFloat> (
            pid (comp), "Comp", juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 0.0f,
            juce::AudioParameterFloatAttributes().withStringFromValueFunction (percentText)));
        global->addChild (std::make_unique<juce::AudioParameterFloat> (
            pid (output), "Output", juce::NormalisableRange<float> (-24.0f, 12.0f, 0.1f), 0.0f,
            juce::AudioParameterFloatAttributes().withStringFromValueFunction (
                [] (float v, int) { return (v > 0.04f ? "+" : "") + juce::String (v, 1) + " dB"; })));
        global->addChild (std::make_unique<juce::AudioParameterFloat> (
            pid (delayToReverb), "Delay to Reverb", juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 0.0f,
            juce::AudioParameterFloatAttributes().withStringFromValueFunction (percentText)));
        global->addChild (std::make_unique<juce::AudioParameterBool> (pid (throwId), "Throw", false));
        global->addChild (std::make_unique<juce::AudioParameterBool> (pid (bypassId), "Bypass", false));
        layout.add (std::move (global));

        return layout;
    }
}
