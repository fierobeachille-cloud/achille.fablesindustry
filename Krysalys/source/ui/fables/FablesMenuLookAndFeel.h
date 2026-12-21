#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include "FablesTheme.h"

// Style Fables des menus déroulants (presets, dé, EFFECTS) : fond sombre mat, texte en Martian Mono, en-têtes de
// catégorie en petites capitales grises. Une instance par éditeur (pas de LookAndFeel statique dans un plugin).
class FablesMenuLookAndFeel : public juce::LookAndFeel_V4
{
public:
    FablesMenuLookAndFeel()
    {
        setColour (juce::PopupMenu::backgroundColourId, Fables::panelRaised);
        setColour (juce::PopupMenu::textColourId, Fables::ink);
        setColour (juce::PopupMenu::headerTextColourId, Fables::inkMuted);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, juce::Colours::white.withAlpha (0.07f));
        setColour (juce::PopupMenu::highlightedTextColourId, Fables::ink);
    }

    juce::Font getPopupMenuFont() override { return juce::Font (Fables::label (12.0f)); }

    void drawPopupMenuSectionHeaderWithOptions (juce::Graphics& g, const juce::Rectangle<int>& area,
                                                const juce::String& sectionName, const juce::PopupMenu::Options&) override
    {
        g.setFont (Fables::label (9.0f).withKerningFactor (0.15f));
        g.setColour (Fables::inkMuted);
        g.drawText (sectionName.toUpperCase(), area.reduced (14, 0).withTrimmedTop (4), juce::Justification::centredLeft, true);
    }
};
