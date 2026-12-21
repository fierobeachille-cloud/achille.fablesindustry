#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include "../ScrollGuard.h"
#include "FablesTheme.h"

// Sélecteur « tube » (réf. `charte graphique/ref boutons et interface/`, 22/10) : une petite flèche en haut, la capsule
// avec le choix courant, une petite flèche en bas. Remplace les rangées Constellation (longues lignes de points) et
// l'ancien bouton de mode à points. Flèche du haut = choix précédent, flèche du bas ou clic sur la capsule = suivant,
// clic droit ou Maj + clic = précédent, molette = parcourt (seulement si allumé et hors défilement, règle v9 §12).
// Toujours en boucle. Éteint : figé et grisé, sans lumière.
// onSelect reçoit l'index du choix dans le paramètre (le processeur pose alors le mini-preset d'un mode, avec undo) ;
// sans onSelect, le paramètre est écrit directement.
class TubeSelector : public juce::Component,
                     public juce::SettableTooltipClient
{
public:
    static constexpr int arrowHeight = 10, gap = 1, pillHeight = 22;
    static constexpr int preferredHeight = arrowHeight * 2 + gap * 2 + pillHeight;  // 44 px
    static constexpr int minimumWidth = 60, maximumWidth = 128;

    TubeSelector (juce::RangedAudioParameter& parameter, juce::Colour accentColour)
        : accent (accentColour),
          attachment (parameter, [this] (float value) { setSelected (juce::roundToInt (value)); })
    {
        if (auto* choice = dynamic_cast<juce::AudioParameterChoice*> (&parameter))
            allNames = choice->choices;

        for (int i = 0; i < allNames.size(); ++i)
            visible.push_back (i);

        setMouseCursor (juce::MouseCursor::PointingHandCursor);
        attachment.sendInitialUpdate();
    }

    std::function<void (int)> onSelect;

    // Ne propose qu'une partie des choix (positions dans le paramètre), ex. 5 divisions sur 8 sur l'écran principal.
    // Une valeur hors de cette liste (réglée dans l'avancé) reste affichée ; les flèches repartent du voisin le plus proche.
    void setVisibleChoices (const std::vector<int>& indices)
    {
        std::vector<int> kept;

        for (auto index : indices)
            if (juce::isPositiveAndBelow (index, allNames.size()))
                kept.push_back (index);

        if (! kept.empty())
            visible = std::move (kept);

        repaint();
    }

    int getNumVisibleChoices() const noexcept { return (int) visible.size(); }
    int getSelected() const noexcept { return selected; }
    juce::String getSelectedName() const { return allNames[selected]; }

    // Largeur conseillée : le choix le plus long tient en entier (bornée).
    int getPreferredWidth() const
    {
        const auto font = labelFont();
        float widest = 0.0f;

        for (auto index : visible)
            widest = juce::jmax (widest, juce::GlyphArrangement::getStringWidth (font, allNames[index].toUpperCase()));

        return juce::jlimit (minimumWidth, maximumWidth, (int) std::ceil (widest) + 22);
    }

    // Choix suivant (+1) ou précédent (-1) parmi les choix proposés, en boucle. Rien si éteint.
    void step (int delta)
    {
        if (! isEnabled() || visible.empty() || (visible.size() < 2 && visible.front() == selected))
            return;

        const auto count = (int) visible.size();
        const auto it = std::find (visible.begin(), visible.end(), selected);
        int position;

        if (it != visible.end())
        {
            position = (((int) (it - visible.begin()) + delta) % count + count) % count;
        }
        else
        {
            // Valeur hors liste : le premier choix proposé au-dessus (suivant) ou en dessous (précédent).
            position = delta > 0 ? 0 : count - 1;

            for (int i = 0; i < count; ++i)
                if (delta > 0 ? visible[(size_t) i] > selected : visible[(size_t) (count - 1 - i)] < selected)
                {
                    position = delta > 0 ? i : count - 1 - i;
                    break;
                }
        }

        const auto next = visible[(size_t) position];

        if (onSelect != nullptr)
            onSelect (next);
        else
            attachment.setValueAsCompleteGesture ((float) next);
    }

    // Libellé court : le mot complet s'il tient, sinon les initiales des premiers mots (HYPER FAST -> H.FAST).
    static juce::String shortLabel (const juce::String& name, const juce::Font& font, float width)
    {
        const auto full = name.toUpperCase();

        if (juce::GlyphArrangement::getStringWidth (font, full) <= width)
            return full;

        auto words = juce::StringArray::fromTokens (full, " -", "");
        words.removeEmptyStrings();

        if (words.size() < 2)
            return full;

        juce::String result;

        for (int i = 0; i < words.size() - 1; ++i)
            result << words[i].substring (0, 1) << ".";

        return result + words[words.size() - 1];
    }

    // Niveau audio de l'effet, 0..1 (déjà lissé) : la lueur respire avec lui. Renvoie vrai s'il faut repeindre.
    bool setLevel (float newLevel) noexcept
    {
        newLevel = juce::jlimit (0.0f, 1.0f, newLevel);
        const bool changed = std::abs (newLevel - level) > 0.01f;
        level = newLevel;
        return changed;
    }

    // Petit éclat au changement de choix (horloge de l'éditeur). Renvoie vrai tant que ça bouge.
    bool advance (float seconds) noexcept
    {
        if (pulse <= 0.0f)
            return false;

        pulse = juce::jmax (0.0f, pulse - seconds / 0.35f);
        return true;
    }

    void paint (juce::Graphics& g) override
    {
        const auto enabled = isEnabled();
        const auto pill = pillBounds();

        if (enabled)
            Fables::softGlow (g, pill.getCentre(), pill.getWidth() * 0.55f, pill.getHeight() * 0.75f, accent,
                              0.16f + 0.22f * level + 0.35f * pulse);

        // Capsule : verre sombre, liseré clair en haut, contour à la couleur de l'effet.
        g.setColour (hovered == Zone::pill && enabled ? Fables::panelRaised.brighter (0.12f) : Fables::panelRaised);
        g.fillRoundedRectangle (pill, pill.getHeight() * 0.5f);
        g.setColour (juce::Colours::white.withAlpha (enabled ? 0.07f : 0.03f));
        g.drawHorizontalLine ((int) pill.getY() + 1, pill.getX() + pill.getHeight() * 0.5f, pill.getRight() - pill.getHeight() * 0.5f);
        g.setColour (enabled ? accent.withAlpha (0.5f + 0.35f * pulse) : Fables::inkOff.withAlpha (0.6f));
        g.drawRoundedRectangle (pill, pill.getHeight() * 0.5f, 1.0f);

        const auto font = labelFont();
        g.setFont (font);
        g.setColour (enabled ? accent.interpolatedWith (Fables::ink, 0.3f) : Fables::inkOff);
        const auto textArea = pill.reduced (8.0f, 0.0f);
        g.drawText (shortLabel (allNames[selected], font, textArea.getWidth()), textArea, juce::Justification::centred, false);

        drawArrow (g, arrowBounds (true), true, enabled);
        drawArrow (g, arrowBounds (false), false, enabled);
    }

    void mouseMove (const juce::MouseEvent& e) override { setHovered (zoneAt (e.position)); }
    void mouseEnter (const juce::MouseEvent& e) override { setHovered (zoneAt (e.position)); }
    void mouseExit (const juce::MouseEvent&) override { setHovered (Zone::none); }

    void mouseUp (const juce::MouseEvent& e) override
    {
        if (! getLocalBounds().contains (e.getPosition()) || e.mouseWasDraggedSinceMouseDown())
            return;

        if (e.mods.isPopupMenu() || e.mods.isShiftDown())
            step (-1);
        else
            step (zoneAt (e.position) == Zone::up ? -1 : 1);
    }

    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override
    {
        if (! isEnabled() || ScrollGuard::isScrolling())
        {
            juce::Component::mouseWheelMove (e, wheel);  // remonte au panneau qui défile
            return;
        }

        // Un cran de molette = un choix ; les pavés tactiles envoient de petits pas : on les cumule.
        wheelAccumulator += wheel.isReversed ? -wheel.deltaY : wheel.deltaY;

        if (std::abs (wheelAccumulator) >= 0.05f)
        {
            step (wheelAccumulator > 0.0f ? -1 : 1);  // molette vers le haut : choix précédent, comme la flèche du haut
            wheelAccumulator = 0.0f;
        }
    }

protected:
    virtual juce::String tooltipFor (const juce::String& choiceName) const
    {
        return choiceName + "  (arrows or click: next / previous)";
    }

private:
    enum class Zone { none, up, pill, down };

    static juce::Font labelFont() { return Fables::label (10.5f).withKerningFactor (0.08f); }

    juce::Rectangle<float> pillBounds() const
    {
        const auto b = getLocalBounds().toFloat();
        return { b.getX() + 0.5f, b.getCentreY() - (float) pillHeight * 0.5f, b.getWidth() - 1.0f, (float) pillHeight };
    }

    juce::Rectangle<float> arrowBounds (bool up) const
    {
        const auto pill = pillBounds();
        const auto width = juce::jmin (28.0f, pill.getWidth() * 0.5f);
        const auto y = up ? pill.getY() - (float) gap - (float) arrowHeight : pill.getBottom() + (float) gap;
        return { pill.getCentreX() - width * 0.5f, y, width, (float) arrowHeight };
    }

    // Petite touche arrondie, chevron à la couleur de l'effet (plus vif au survol).
    void drawArrow (juce::Graphics& g, juce::Rectangle<float> box, bool up, bool enabled) const
    {
        const auto isHovered = enabled && hovered == (up ? Zone::up : Zone::down);
        g.setColour (isHovered ? Fables::panelRaised.brighter (0.15f) : Fables::panelRaised.withAlpha (0.85f));
        g.fillRoundedRectangle (box, 3.0f);
        g.setColour (juce::Colours::white.withAlpha (enabled ? (isHovered ? 0.16f : 0.07f) : 0.04f));
        g.drawRoundedRectangle (box.reduced (0.5f), 3.0f, 1.0f);

        const auto c = box.getCentre();
        const auto w = 3.6f, h = 2.0f;
        juce::Path chevron;
        chevron.startNewSubPath (c.x - w, up ? c.y + h : c.y - h);
        chevron.lineTo (c.x, up ? c.y - h : c.y + h);
        chevron.lineTo (c.x + w, up ? c.y + h : c.y - h);

        const auto colour = ! enabled ? Fables::inkOff : (isHovered ? accent.brighter (0.3f) : accent.withAlpha (0.85f));
        g.setColour (colour);
        g.strokePath (chevron, juce::PathStrokeType (1.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    Zone zoneAt (juce::Point<float> p) const
    {
        const auto pill = pillBounds();

        if (p.y < pill.getY())
            return Zone::up;

        if (p.y > pill.getBottom())
            return Zone::down;

        return Zone::pill;
    }

    void setHovered (Zone zone)
    {
        if (zone != hovered)
        {
            hovered = zone;
            repaint();
        }
    }

    void setSelected (int index)
    {
        index = juce::jlimit (0, juce::jmax (0, allNames.size() - 1), index);

        if (index != selected)
            pulse = 1.0f;

        selected = index;
        setTooltip (tooltipFor (allNames[selected]));
        repaint();
    }

    juce::Colour accent;
    juce::StringArray allNames;
    std::vector<int> visible;  // positions proposées (index dans le paramètre)
    int selected = 0;
    Zone hovered = Zone::none;
    float level = 0.0f, pulse = 0.0f, wheelAccumulator = 0.0f;
    juce::ParameterAttachment attachment;
};
