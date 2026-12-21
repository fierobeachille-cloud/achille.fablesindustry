#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include "../dsp/EffectModule.h"
#include "fables/FablesTheme.h"

// Menu déroulant EFFECTS (brief v11 §2) : s'ouvre sous le titre EFFECTS, dans la fenêtre du plugin (comme la liste des
// presets : fiable dans FL). Les effets rangés par catégorie (un en-tête par catégorie), une case cochée devant chaque
// effet affiché et sa pastille de couleur. Un clic affiche / masque l'effet SANS fermer le menu, pour en cocher
// plusieurs d'affilée. Effet masqué = éteint (bypassé), plus de jauge à côté de la fleur, CPU nul (brief v9 §8).
namespace EffectsMenu
{
    struct Entry
    {
        int module = -1;
        juce::String name;
        juce::Colour colour;
        ModuleCategory category = ModuleCategory::color;
    };

    // Une ligne : case, pastille de couleur, nom. Elle gère son clic elle-même (le menu reste ouvert).
    class Row : public juce::PopupMenu::CustomComponent
    {
    public:
        Row (Entry e, std::function<bool (int)> isShown, std::function<void (int, bool)> setShown)
            : juce::PopupMenu::CustomComponent (false),
              entry (std::move (e)), isVisible (std::move (isShown)), setVisible (std::move (setShown))
        {
            setTitle (entry.name);
        }

        void getIdealSize (int& idealWidth, int& idealHeight) override
        {
            idealWidth = 230;
            idealHeight = 28;
        }

        void paint (juce::Graphics& g) override
        {
            const bool shown = isVisible != nullptr && isVisible (entry.module);
            auto area = getLocalBounds().toFloat();

            if (isItemHighlighted())
            {
                g.setColour (juce::Colours::white.withAlpha (0.06f));
                g.fillRoundedRectangle (area.reduced (4.0f, 1.0f), 4.0f);
            }

            area.removeFromLeft (12.0f);

            // Case : remplie et cochée quand l'effet est affiché (couleur de l'effet seule).
            const auto box = area.removeFromLeft (14.0f).withSizeKeepingCentre (13.0f, 13.0f);
            g.setColour (shown ? entry.colour : Fables::inkOff);
            g.drawRoundedRectangle (box, 3.0f, 1.2f);

            if (shown)
            {
                juce::Path tick;
                tick.startNewSubPath (box.getX() + 3.0f, box.getCentreY());
                tick.lineTo (box.getX() + 5.6f, box.getBottom() - 3.2f);
                tick.lineTo (box.getRight() - 2.8f, box.getY() + 3.2f);
                g.strokePath (tick, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            }

            area.removeFromLeft (10.0f);
            g.setColour (entry.colour.withAlpha (shown ? 1.0f : 0.4f));
            g.fillEllipse (area.removeFromLeft (8.0f).withSizeKeepingCentre (8.0f, 8.0f));
            area.removeFromLeft (10.0f);

            g.setFont (Fables::title (11.0f));
            g.setColour (shown ? Fables::ink : Fables::inkMuted);
            g.drawText (entry.name.toUpperCase(), area, juce::Justification::centredLeft, true);
        }

        void mouseUp (const juce::MouseEvent& e) override
        {
            if (getLocalBounds().contains (e.getPosition()))
                toggle();
        }

        bool keyPressed (const juce::KeyPress& key) override
        {
            if (key == juce::KeyPress::returnKey || key == juce::KeyPress::spaceKey)
            {
                toggle();
                return true;
            }

            return false;
        }

    private:
        void toggle()
        {
            if (isVisible != nullptr && setVisible != nullptr)
                setVisible (entry.module, ! isVisible (entry.module));

            repaint();
        }

        Entry entry;
        std::function<bool (int)> isVisible;
        std::function<void (int, bool)> setVisible;
    };

    // Le menu complet : catégories dans l'ordre du catalogue, seulement celles qui ont des effets.
    inline juce::PopupMenu build (const std::vector<Entry>& entries, const std::function<bool (int)>& isVisible,
                                  const std::function<void (int, bool)>& setVisible)
    {
        juce::PopupMenu menu;

        for (const auto category : { ModuleCategory::modulation, ModuleCategory::space, ModuleCategory::color, ModuleCategory::creative })
        {
            bool headerAdded = false;

            for (const auto& entry : entries)
            {
                if (entry.category != category)
                    continue;

                if (! headerAdded)
                {
                    menu.addSectionHeader (categoryName (category).toUpperCase());
                    headerAdded = true;
                }

                menu.addCustomItem (entry.module + 1, std::make_unique<Row> (entry, isVisible, setVisible), nullptr, entry.name);
            }
        }

        return menu;
    }
}
