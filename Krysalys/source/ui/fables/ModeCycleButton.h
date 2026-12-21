#pragma once

#include "TubeSelector.h"

// Mode d'un effet en UN seul petit bouton (brief v12 §2.2), dessiné en sélecteur « tube » depuis le 22/10 : flèche du
// haut = mode précédent, flèche du bas ou clic = suivant, clic droit ou Maj + clic = précédent, molette = parcourt.
// Effet éteint : figé et grisé. Même contrat que TubeSelector (onSelect reçoit l'index du mode).
class ModeCycleButton : public TubeSelector
{
public:
    ModeCycleButton (juce::RangedAudioParameter& parameter, juce::Colour accentColour)
        : TubeSelector (parameter, accentColour)
    {
        setTooltip (tooltipFor (getSelectedName()));
    }

    int getNumModes() const noexcept { return getNumVisibleChoices(); }

protected:
    juce::String tooltipFor (const juce::String& modeName) const override
    {
        return modeName + "  (click: next mode, right-click: previous)";
    }
};
