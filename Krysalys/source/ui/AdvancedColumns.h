#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include "ScrollGuard.h"
#include "Theme.h"

// Réglages avancés en colonnes (brief v12 §3, voir docs/ADVANCED-AVIS.md) : un panneau d'effet par colonne de largeur
// fixe, de gauche à droite dans l'ordre de la chaîne. Une colonne plus haute que la fenêtre défile verticalement
// à l'intérieur ; la vue entière défile horizontalement.
namespace AdvancedColumns
{
    inline constexpr int columnWidth = 250;
    inline constexpr int barThickness = 6;

    // Défilement vertical d'une colonne. La molette ne la fait défiler que si elle dépasse et n'est pas en butée
    // dans ce sens, et sans Maj ; sinon elle remonte à la vue, qui défile horizontalement.
    class ColumnViewport : public juce::Viewport
    {
    public:
        ColumnViewport()
        {
            setScrollBarsShown (true, false);
            setScrollBarThickness (barThickness);
            getVerticalScrollBar().setColour (juce::ScrollBar::thumbColourId, Theme::grid.brighter (0.5f));
        }

        void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override
        {
            const auto delta = wheel.isReversed ? -wheel.deltaY : wheel.deltaY;
            const auto* content = getViewedComponent();
            const auto overflow = content != nullptr ? content->getHeight() - getMaximumVisibleHeight() : 0;
            const auto y = getViewPositionY();
            const bool canMove = overflow > 0 && ! e.mods.isShiftDown() && delta != 0.0f
                              && ((delta < 0.0f && y < overflow) || (delta > 0.0f && y > 0));

            if (canMove)
            {
                ScrollGuard::markScroll();
                setViewPosition (0, juce::jlimit (0, overflow, y - juce::roundToInt (delta * 300.0f)));
                return;
            }

            juce::Component::mouseWheelMove (e, wheel);  // remonte à la vue horizontale
        }
    };

    // Une colonne : le panneau de l'effet dans sa zone qui défile verticalement.
    class Column : public juce::Component
    {
    public:
        explicit Column (juce::Component& panelToShow) : panel (panelToShow)
        {
            viewport.setViewedComponent (&panel, false);
            addAndMakeVisible (viewport);
        }

        // Hauteur voulue du panneau (dépend de la largeur), donnée par l'éditeur.
        std::function<int()> panelHeight;

        void resized() override
        {
            // La place de la barre de défilement est toujours gardée : la largeur du panneau ne saute pas.
            viewport.setBounds (getLocalBounds());
            panel.setSize (getWidth() - barThickness - 2, juce::jmax (1, panel.getHeight()));
            panel.setSize (panel.getWidth(), panelHeight != nullptr ? panelHeight() : panel.getHeight());
        }

        juce::Viewport& getViewport() noexcept { return viewport; }

    private:
        juce::Component& panel;
        ColumnViewport viewport;
    };

    // Vue entière : défile horizontalement (molette verticale = horizontale, Maj + molette aussi).
    class HorizontalViewport : public juce::Viewport
    {
    public:
        HorizontalViewport()
        {
            setScrollBarsShown (false, true);
            setScrollBarThickness (barThickness);
            getHorizontalScrollBar().setColour (juce::ScrollBar::thumbColourId, Theme::grid.brighter (0.5f));
        }

        std::function<void()> onScroll;

        void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& wheel) override
        {
            const auto* content = getViewedComponent();
            const auto overflow = content != nullptr ? content->getWidth() - getMaximumVisibleWidth() : 0;

            if (overflow <= 0)
                return;

            const auto raw = wheel.deltaX != 0.0f ? wheel.deltaX : wheel.deltaY;
            const auto delta = wheel.isReversed ? -raw : raw;
            ScrollGuard::markScroll();
            setViewPosition (juce::jlimit (0, overflow, getViewPositionX() - juce::roundToInt (delta * 400.0f)), 0);
        }

        void visibleAreaChanged (const juce::Rectangle<int>&) override
        {
            if (onScroll != nullptr)
                onScroll();
        }
    };

    // Repère de bord : dégradé sombre qui dit « il reste des colonnes de ce côté ».
    class EdgeFade : public juce::Component
    {
    public:
        explicit EdgeFade (bool leftSide) : left (leftSide) { setInterceptsMouseClicks (false, false); }

        void paint (juce::Graphics& g) override
        {
            const auto b = getLocalBounds().toFloat();
            const auto dark = Theme::background.withAlpha (0.85f);
            juce::ColourGradient gradient (dark, left ? b.getX() : b.getRight(), 0.0f,
                                           dark.withAlpha (0.0f), left ? b.getRight() : b.getX(), 0.0f, false);
            g.setGradientFill (gradient);
            g.fillRect (b);
            g.setColour (Theme::cyan.withAlpha (0.5f));
            g.fillRect (left ? b.getX() : b.getRight() - 2.0f, b.getCentreY() - 18.0f, 2.0f, 36.0f);
        }

    private:
        bool left;
    };
}
