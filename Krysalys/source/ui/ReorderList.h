#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include "Theme.h"

// Liste de rangées (bandes d'effet de l'écran principal, ou colonnes des réglages avancés : horizontal = vrai,
// v12 §3) qu'on réordonne par
// glisser-déposer avec leur poignée (brief v9 §3) : la rangée suit la souris, un trait montre où elle va
// tomber, les autres se décalent en douceur. Au lâcher, onReorder reçoit le nouvel ordre des modules.
// Les composants des rangées appartiennent à l'appelant ; la liste les ajoute comme enfants et les place.
class ReorderList : public juce::Component
{
public:
    ReorderList()
    {
        indicator.setInterceptsMouseClicks (false, false);
        addChildComponent (indicator);
    }

    struct Row
    {
        juce::Component* component = nullptr;
        int module = -1;  // index du module dans le rack
    };

    // Rangées affichées, dans l'ordre de la chaîne. Hauteur de chaque rangée donnée par heightOf.
    void setRows (std::vector<Row> newRows)
    {
        if (dragging >= 0)
            return;  // pas de réorganisation sous la souris pendant un glisser

        for (auto& row : rows)
            if (std::none_of (newRows.begin(), newRows.end(), [&row] (const Row& r) { return r.component == row.component; }))
                removeChildComponent (row.component);

        rows = std::move (newRows);

        for (auto& row : rows)
            if (row.component->getParentComponent() != this)
                addAndMakeVisible (row.component);

        indicator.toFront (false);
        layoutRows (false);
    }

    std::function<int (int module)> heightOf;  // vertical : hauteur de chaque rangée ; horizontal : largeur de chaque colonne
    std::function<void (const std::vector<int>& modulesInNewOrder)> onReorder;
    int gap = 6;
    bool horizontal = false;  // colonnes de gauche à droite (pleine hauteur) au lieu de rangées de haut en bas

    // Longueur du contenu dans le sens de la liste (hauteur, ou largeur en horizontal).
    int getContentHeight() const
    {
        int height = 0;

        for (const auto& row : rows)
            height += rowHeight (row) + gap;

        return juce::jmax (0, height - gap);
    }

    int getContentLength() const { return getContentHeight(); }
    int getNumRows() const noexcept { return (int) rows.size(); }

    // Coordonnée dans le sens de la liste. Défini avant son premier usage : Clang (Mac) l'exige pour un type « auto ».
    template <typename Point>
    auto along (Point p) const { return horizontal ? p.x : p.y; }

    void resized() override { layoutRows (false); }

    // Appelés par la poignée de la rangée (événements de souris de la poignée).
    void startDrag (int module, const juce::MouseEvent& e)
    {
        dragging = indexOf (module);

        if (dragging < 0)
            return;

        auto* component = rows[(size_t) dragging].component;
        grabOffset = along (e.getEventRelativeTo (this).position) - (float) along (component->getPosition());
        dropIndex = dragging;
        component->toFront (false);
        indicator.toFront (false);
    }

    void dragTo (const juce::MouseEvent& e)
    {
        if (dragging < 0)
            return;

        auto* component = rows[(size_t) dragging].component;
        const auto size = horizontal ? component->getWidth() : component->getHeight();
        const auto length = horizontal ? getWidth() : getHeight();
        const auto y = juce::jlimit (-size / 2, length - size / 2,
                                     juce::roundToInt (along (e.getEventRelativeTo (this).position) - grabOffset));
        component->setTopLeftPosition (horizontal ? y : component->getX(), horizontal ? component->getY() : y);

        // Nouvelle place : le nombre de rangées dont le centre est avant le centre de la rangée tirée.
        const auto centre = y + size / 2;
        int index = 0, top = 0;

        for (int i = 0; i < (int) rows.size(); ++i)
        {
            if (i == dragging)
                continue;

            const auto h = rowHeight (rows[(size_t) i]);

            if (top + h / 2 < centre)
                ++index;

            top += h + gap;
        }

        if (index != dropIndex || ! indicator.isVisible())
        {
            dropIndex = index;
            layoutRows (true);
        }
    }

    void endDrag()
    {
        if (dragging < 0)
            return;

        const auto from = dragging;
        const auto to = dropIndex;
        dragging = -1;
        indicator.setVisible (false);

        auto moved = rows[(size_t) from];
        rows.erase (rows.begin() + from);
        rows.insert (rows.begin() + to, moved);
        layoutRows (true);

        if (from != to && onReorder != nullptr)
        {
            std::vector<int> modules;

            for (const auto& row : rows)
                modules.push_back (row.module);

            onReorder (modules);
        }
    }

    bool isDragging() const noexcept { return dragging >= 0; }

private:
    // Trait lumineux qui montre où la rangée va tomber.
    struct Indicator : public juce::Component
    {
        void paint (juce::Graphics& g) override
        {
            const auto b = getLocalBounds().toFloat();
            g.setColour (Theme::cyan.withAlpha (0.25f));
            g.fillRoundedRectangle (b, b.getHeight() * 0.5f);
            g.setColour (Theme::cyan);
            g.fillRoundedRectangle (b.reduced (0.0f, b.getHeight() * 0.3f), 1.0f);
        }
    };

    int indexOf (int module) const
    {
        for (int i = 0; i < (int) rows.size(); ++i)
            if (rows[(size_t) i].module == module)
                return i;

        return -1;
    }

    int rowHeight (const Row& row) const
    {
        return heightOf != nullptr ? heightOf (row.module) : (horizontal ? row.component->getWidth() : row.component->getHeight());
    }

    // Rectangle d'une rangée à la position « at » du sens de la liste, de longueur « length ».
    juce::Rectangle<int> slotBounds (int at, int length) const
    {
        return horizontal ? juce::Rectangle<int> (at, 0, length, getHeight()) : juce::Rectangle<int> (0, at, getWidth(), length);
    }

    juce::Rectangle<int> indicatorBounds (int at) const
    {
        return horizontal ? juce::Rectangle<int> (at - gap / 2 - 3, 0, 6, getHeight()) : juce::Rectangle<int> (0, at - gap / 2 - 3, getWidth(), 6);
    }

    // Place les rangées ; pendant un glisser, les autres rangées laissent un trou à l'endroit du dépôt.
    void layoutRows (bool animate)
    {
        auto& animator = juce::Desktop::getInstance().getAnimator();
        int y = 0, slot = 0;

        auto place = [&] (const Row& row)
        {
            const auto target = slotBounds (y, rowHeight (row));

            if (animate)
                animator.animateComponent (row.component, target, 1.0f, 120, false, 1.0, 1.0);
            else
                row.component->setBounds (target);

            y += rowHeight (row) + gap;
        };

        for (int i = 0; i < (int) rows.size(); ++i)
        {
            if (i == dragging)
                continue;

            if (dragging >= 0 && slot == dropIndex)
            {
                indicator.setBounds (indicatorBounds (y));
                indicator.setVisible (true);
                y += rowHeight (rows[(size_t) dragging]) + gap;
            }

            place (rows[(size_t) i]);
            ++slot;
        }

        if (dragging >= 0)
        {
            if (dropIndex >= slot)
            {
                indicator.setBounds (indicatorBounds (y));
                indicator.setVisible (true);
            }

            // La rangée tirée garde sa taille et suit la souris (pas d'animation).
            auto* component = rows[(size_t) dragging].component;
            const auto bounds = slotBounds (0, rowHeight (rows[(size_t) dragging]));
            component->setSize (bounds.getWidth(), bounds.getHeight());
        }
    }

    std::vector<Row> rows;
    Indicator indicator;
    int dragging = -1, dropIndex = -1;
    float grabOffset = 0.0f;
};
