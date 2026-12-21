#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

// Écriture d'un paramètre depuis l'interface (thread GUI), comme un vrai geste de l'utilisateur :
// - rien n'est envoyé si la valeur ne change pas (pas de rafale de notifications vers l'hôte) ;
// - chaque écriture est enveloppée dans begin / endChangeGesture (l'hôte voit un réglage complet,
//   jamais un « performEdit » orphelin).
namespace ParameterWrite
{
    // Vrai si la valeur normalisée donnerait une autre valeur réelle (après arrondi au pas du paramètre).
    inline bool differs (const juce::RangedAudioParameter& parameter, float normalised)
    {
        const auto current = parameter.convertFrom0to1 (parameter.getValue());
        const auto target = parameter.convertFrom0to1 (juce::jlimit (0.0f, 1.0f, normalised));
        return std::abs (current - target) > 1.0e-5f * juce::jmax (1.0f, std::abs (target));
    }

    inline void normalised (juce::RangedAudioParameter& parameter, float value)
    {
        if (! differs (parameter, value))
            return;

        parameter.beginChangeGesture();
        parameter.setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, value));
        parameter.endChangeGesture();
    }

    // Valeur réelle (ms, Hz, %, index d'un choix...).
    inline void real (juce::RangedAudioParameter& parameter, float value)
    {
        normalised (parameter, parameter.convertTo0to1 (value));
    }

    inline void real (juce::AudioProcessorValueTreeState& apvts, const juce::String& id, float value)
    {
        if (auto* parameter = apvts.getParameter (id))
            real (*parameter, value);
        else
            jassertfalse;  // identifiant inconnu
    }
}
