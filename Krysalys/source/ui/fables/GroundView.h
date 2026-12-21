#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include "FablesTheme.h"

// Fond de l'éditeur (brief v10 étape 4) : grille de points Fables sur fond presque noir, colonne des effets un peu
// plus claire, séparation avec la fleur, titre « ADVANCED SETTINGS » dans les réglages avancés.
// Opaque et mis en cache (setBufferedToImage) : redessiné seulement quand la mise en page change, jamais par image.
class GroundView : public juce::Component
{
public:
    GroundView()
    {
        setOpaque (true);
        setBufferedToImage (true);
        setInterceptsMouseClicks (false, false);
    }

    // Zone de la colonne des effets, séparation verticale (fleur affichée), titre des réglages avancés.
    void setLayout (juce::Rectangle<int> rackArea, bool withDivider, juce::Rectangle<int> advancedTitleArea, bool withAdvancedTitle)
    {
        if (rackArea == rack && withDivider == divider && advancedTitleArea == titleArea && withAdvancedTitle == title)
            return;

        rack = rackArea;
        divider = withDivider;
        titleArea = advancedTitleArea;
        title = withAdvancedTitle;
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        Fables::paintGround (g, getLocalBounds().toFloat());

        g.setColour (Fables::panel.withAlpha (0.35f));
        g.fillRect (rack);

        if (divider)
        {
            g.setColour (juce::Colours::white.withAlpha (0.06f));
            g.drawVerticalLine (rack.getX(), (float) rack.getY(), (float) rack.getBottom());
        }

        if (title)
        {
            g.setFont (Fables::label (9.0f).withKerningFactor (0.12f));
            g.setColour (Fables::inkMuted);
            g.drawText ("ADVANCED SETTINGS", titleArea, juce::Justification::centredRight, false);
        }
    }

private:
    juce::Rectangle<int> rack, titleArea;
    bool divider = false, title = false;
};
