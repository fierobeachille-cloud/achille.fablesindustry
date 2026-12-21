#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include "Theme.h"

// Petits contrôles dessinés à la main, partagés par toute l'interface.

// Bouton On/Off d'un module (pictogramme power, lueur à la couleur du module).
class PowerButton : public juce::Button
{
public:
    explicit PowerButton (juce::Colour accentColour) : juce::Button ("Power"), accent (accentColour) {}

    void paintButton (juce::Graphics& g, bool highlighted, bool) override
    {
        auto b = getLocalBounds().toFloat().reduced (2.0f);
        const auto size = juce::jmin (b.getWidth(), b.getHeight());
        b = b.withSizeKeepingCentre (size, size);

        const bool on = getToggleState();
        const auto colour = on ? accent : Theme::textDim.brighter (highlighted ? 0.5f : 0.0f);

        if (on)
        {
            g.setColour (accent.withAlpha (0.16f));
            g.fillEllipse (b);
        }

        g.setColour (colour.withAlpha (on ? 0.9f : 0.6f));
        g.drawEllipse (b.reduced (0.5f), 1.0f);

        const auto centre = b.getCentre();
        const auto r = size * 0.24f;
        juce::Path p;
        p.addCentredArc (centre.x, centre.y, r, r, 0.0f, 0.75f, juce::MathConstants<float>::twoPi - 0.75f, true);
        p.startNewSubPath (centre.x, centre.y - r * 1.3f);
        p.lineTo (centre.x, centre.y - r * 0.25f);

        g.setColour (colour);
        g.strokePath (p, juce::PathStrokeType (1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

private:
    juce::Colour accent;
};

// Bouton icône (flèches, undo/redo, save). L'icône est un chemin dans un carré 0-1.
class IconButton : public juce::Button
{
public:
    IconButton (const juce::String& name, juce::Path iconPath) : juce::Button (name), icon (std::move (iconPath)) {}

    void paintButton (juce::Graphics& g, bool highlighted, bool down) override
    {
        const auto colour = ! isEnabled() ? Theme::textDim.withAlpha (0.3f)
                                          : (highlighted || down ? Theme::text : Theme::textDim.brighter (0.4f));

        auto p = icon;
        p.applyTransform (p.getTransformToScaleToFit (getLocalBounds().toFloat().reduced ((float) getHeight() * 0.3f), true));

        g.setColour (colour);
        g.strokePath (p, juce::PathStrokeType (1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

private:
    juce::Path icon;
};

// Bouton à bascule avec pictogramme (bypass, œil, clé, cadenas) : allumé = couleur d'accent.
class GlyphToggle : public juce::Button
{
public:
    GlyphToggle (const juce::String& name, juce::Path glyphPath, juce::Colour accentColour, bool filledGlyph = false)
        : juce::Button (name), glyph (std::move (glyphPath)), accent (accentColour), filled (filledGlyph)
    {
        setClickingTogglesState (true);
    }

    // Texte court à côté de l'icône (ex. « ADVANCED »). Vide = icône seule.
    void setCaption (const juce::String& captionText) { caption = captionText; repaint(); }

    void paintButton (juce::Graphics& g, bool highlighted, bool) override
    {
        const bool on = getToggleState();
        const auto b = getLocalBounds().toFloat().reduced (2.0f, 5.0f);

        // États : repos / survol (contour lumineux) / actif (fond allumé + lueur).
        if (on)
        {
            g.setColour (accent.withAlpha (0.1f));
            g.fillRoundedRectangle (b.expanded (2.0f), 6.0f);
            g.setColour (accent.withAlpha (0.24f));
            g.fillRoundedRectangle (b, 5.0f);
        }

        if (on || highlighted)
        {
            g.setColour (accent.withAlpha (on ? 0.85f : 0.5f));
            g.drawRoundedRectangle (b.reduced (0.5f), 5.0f, 1.2f);
        }

        auto content = b.reduced (6.0f, 0.0f);
        auto iconArea = caption.isEmpty() ? content : content.removeFromLeft (content.getHeight());

        auto p = glyph;
        p.applyTransform (p.getTransformToScaleToFit (iconArea.reduced (iconArea.getHeight() * 0.16f), true));
        const auto colour = on ? accent.brighter (0.3f) : Theme::text.withAlpha (highlighted ? 1.0f : 0.8f);
        g.setColour (colour);

        if (filled)
            g.fillPath (p);
        else
            g.strokePath (p, juce::PathStrokeType (on ? 2.2f : 1.7f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        if (caption.isNotEmpty())
        {
            g.setFont (Theme::font (10.0f));  // étiquette en Martian Mono (brief v10)
            g.setColour (colour);
            g.drawText (caption, content.withTrimmedLeft (4.0f), juce::Justification::centredLeft, false);
        }
    }

private:
    juce::Path glyph;
    juce::Colour accent;
    bool filled;
    juce::String caption;
};

// Poignée de glisser-déposer (6 points ⋮⋮) : on attrape la bande d'effet pour changer sa place dans la chaîne.
class DragHandle : public juce::Component,
                   public juce::SettableTooltipClient
{
public:
    DragHandle()
    {
        setMouseCursor (juce::MouseCursor::DraggingHandCursor);
        setTooltip ("Drag to change the order of the effects");
        setRepaintsOnMouseActivity (true);
    }

    std::function<void (const juce::MouseEvent&)> onDragStart, onDrag, onDragEnd;

    void paint (juce::Graphics& g) override
    {
        const auto hot = isMouseOverOrDragging();
        g.setColour (hot ? Theme::text : Theme::textDim.brighter (0.2f));

        const auto c = getLocalBounds().toFloat().getCentre();
        constexpr float dot = 2.4f, spacing = 5.0f;

        for (int column = 0; column < 2; ++column)
            for (int row = 0; row < 3; ++row)
                g.fillEllipse (juce::Rectangle<float> (dot, dot).withCentre ({ c.x + ((float) column - 0.5f) * spacing,
                                                                               c.y + ((float) row - 1.0f) * spacing }));
    }

    void mouseDown (const juce::MouseEvent& e) override { if (onDragStart != nullptr) onDragStart (e); }
    void mouseDrag (const juce::MouseEvent& e) override { if (onDrag != nullptr) onDrag (e); }
    void mouseUp (const juce::MouseEvent& e) override { if (onDragEnd != nullptr) onDragEnd (e); }
};

// Case à cocher dessinée (pas l'apparence par défaut de JUCE) : carré arrondi, coche à la couleur d'accent.
class CheckBox : public juce::Button
{
public:
    CheckBox (const juce::String& name, juce::Colour accentColour) : juce::Button (name), accent (accentColour)
    {
        setClickingTogglesState (true);
    }

    void paintButton (juce::Graphics& g, bool highlighted, bool) override
    {
        const auto on = getToggleState();
        const auto box = getLocalBounds().toFloat().withSizeKeepingCentre (16.0f, 16.0f);

        g.setColour (on ? accent.withAlpha (0.25f) : Theme::background);
        g.fillRoundedRectangle (box, 3.0f);
        g.setColour (on ? accent : Theme::grid.brighter (highlighted ? 1.0f : 0.5f));
        g.drawRoundedRectangle (box.reduced (0.5f), 3.0f, highlighted ? 1.5f : 1.0f);

        if (on)
        {
            juce::Path tick;
            tick.startNewSubPath (box.getX() + 3.5f, box.getCentreY());
            tick.lineTo (box.getX() + 6.8f, box.getBottom() - 4.0f);
            tick.lineTo (box.getRight() - 3.5f, box.getY() + 4.0f);
            g.setColour (accent.brighter (0.3f));
            g.strokePath (tick, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
    }

private:
    juce::Colour accent;
};

// Touche texte (ADD, CLOSE...) : contour discret au survol, remplissage net quand elle est active.
class TextKey : public juce::Button
{
public:
    TextKey (const juce::String& text, juce::Colour accentColour) : juce::Button (text), accent (accentColour) {}

    void paintButton (juce::Graphics& g, bool highlighted, bool down) override
    {
        const auto b = getLocalBounds().toFloat().reduced (1.0f);
        g.setColour (down ? accent.withAlpha (0.35f) : accent.withAlpha (highlighted ? 0.18f : 0.08f));
        g.fillRoundedRectangle (b, 4.0f);
        g.setColour (accent.withAlpha (highlighted ? 0.9f : 0.5f));
        g.drawRoundedRectangle (b, 4.0f, 1.0f);
        g.setColour (highlighted ? Theme::text : accent.brighter (0.2f));
        g.setFont (Theme::font (12.0f, true));
        g.drawText (getButtonText(), b, juce::Justification::centred, false);
    }

private:
    juce::Colour accent;
};

// Titre cliquable (ex. « EFFECTS ») : texte légèrement lumineux et petite flèche, pour montrer qu'on peut cliquer.
class GlowTitleButton : public juce::Button
{
public:
    GlowTitleButton (const juce::String& text, juce::Colour accentColour) : juce::Button (text), accent (accentColour)
    {
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
    }

    void paintButton (juce::Graphics& g, bool highlighted, bool down) override
    {
        auto b = getLocalBounds().toFloat();
        const auto glowAlpha = down ? 0.3f : (highlighted ? 0.22f : 0.1f);

        g.setColour (accent.withAlpha (glowAlpha));
        g.fillRoundedRectangle (b.reduced (0.0f, 3.0f), 5.0f);
        g.setColour (accent.withAlpha (highlighted ? 0.8f : 0.35f));
        g.drawRoundedRectangle (b.reduced (0.5f, 3.5f), 5.0f, 1.0f);

        g.setFont (Theme::font (12.0f, true).withKerningFactor (0.18f));
        auto textArea = b.reduced (10.0f, 0.0f);
        const auto arrowArea = textArea.removeFromRight (10.0f);
        Theme::drawDigitalText (g, getButtonText(), textArea, juce::Justification::centredLeft,
                                highlighted ? Theme::text : accent.brighter (0.4f));

        juce::Path arrow;
        arrow.addTriangle (0.0f, 0.0f, 7.0f, 0.0f, 3.5f, 4.0f);
        g.setColour (accent.withAlpha (0.9f));
        g.fillPath (arrow, juce::AffineTransform::translation (arrowArea.getX(), arrowArea.getCentreY() - 2.0f));
    }

private:
    juce::Colour accent;
};

// Bouton texte compact (A / B).
class SlotButton : public juce::Button
{
public:
    explicit SlotButton (const juce::String& text) : juce::Button (text) {}

    void paintButton (juce::Graphics& g, bool highlighted, bool) override
    {
        const bool on = getToggleState();
        const auto b = getLocalBounds().toFloat().reduced (3.0f, 6.0f);

        if (on)
        {
            g.setColour (Theme::cyan.withAlpha (0.14f));
            g.fillRoundedRectangle (b, 4.0f);
            g.setColour (Theme::cyan.withAlpha (0.6f));
            g.drawRoundedRectangle (b, 4.0f, 1.0f);
        }

        g.setColour (on ? Theme::cyan : (highlighted ? Theme::text : Theme::textDim));
        g.setFont (Theme::font (13.0f, true));
        g.drawText (getButtonText(), b, juce::Justification::centred);
    }
};

// Choix d'un paramètre par étiquettes cliquables (style « saveurs » ToneFlex).
class ChoiceChips : public juce::Component
{
public:
    ChoiceChips (juce::RangedAudioParameter& parameter, juce::Colour accentColour)
        : accent (accentColour),
          attachment (parameter, [this] (float value) { selected = juce::roundToInt (value); repaint(); })
    {
        if (auto* choice = dynamic_cast<juce::AudioParameterChoice*> (&parameter))
            names = choice->choices;

        setMouseCursor (juce::MouseCursor::PointingHandCursor);
        attachment.sendInitialUpdate();
    }

    void paint (juce::Graphics& g) override
    {
        // Rangée de « touches » : le segment actif s'allume, le mot est écrit en étiquette (Martian Mono, brief v10).
        g.setFont (Theme::font ((names.size() + rows - 1) / rows > 4 ? 9.0f : 10.0f));

        for (int i = 0; i < names.size(); ++i)
        {
            const auto r = chipBounds (i);
            const bool isSelected = i == selected;
            const bool isHovered = i == hovered;

            g.setColour (isSelected ? accent.withAlpha (0.28f) : Theme::background.withAlpha (isHovered ? 0.95f : 0.7f));
            g.fillRoundedRectangle (r, 3.0f);

            if (isSelected)
            {
                // Lueur de la touche allumée.
                g.setColour (accent.withAlpha (0.12f));
                g.fillRoundedRectangle (r.expanded (2.0f), 4.0f);
                g.setColour (accent);
                g.fillRect (r.getX() + 4.0f, r.getY(), r.getWidth() - 8.0f, 2.0f);
            }

            g.setColour (isSelected ? accent.withAlpha (0.9f) : Theme::grid.brighter (isHovered ? 0.9f : 0.4f));
            g.drawRoundedRectangle (r.reduced (0.5f), 3.0f, 1.0f);

            g.setColour (isSelected ? Theme::text : Theme::textDim.brighter (isHovered ? 0.6f : 0.15f));
            g.drawFittedText (names[i].toUpperCase(), r.toNearestInt().reduced (2, 0), juce::Justification::centred, 1, 0.7f);
        }
    }

    void mouseMove (const juce::MouseEvent& e) override { setHovered (isEnabled() ? indexAt (e.position) : -1); }
    void mouseExit (const juce::MouseEvent&) override { setHovered (-1); }

    void mouseUp (const juce::MouseEvent& e) override
    {
        // Effet éteint : les modes sont figés.
        if (! isEnabled())
            return;

        const auto index = indexAt (e.position);

        if (index < 0)
            return;

        // Avec onSelect, le clic déclenche une action (ex. mode cranté qui pose plusieurs réglages),
        // même sur l'étiquette déjà choisie (pour revenir aux valeurs du mode).
        if (onSelect != nullptr)
            onSelect (index);
        else if (index != selected)
            attachment.setValueAsCompleteGesture ((float) index);
    }

    std::function<void (int)> onSelect;

    // Touches réparties sur plusieurs rangées (beaucoup de choix, ex. les 12 divisions du halftime).
    void setRows (int numRows) { rows = juce::jmax (1, numRows); repaint(); }
    int getRows() const noexcept { return rows; }

private:
    juce::Rectangle<float> chipBounds (int index) const
    {
        constexpr float gap = 3.0f;
        const auto perRow = (names.size() + rows - 1) / rows;
        const auto count = (float) juce::jmax (1, perRow);
        const auto w = ((float) getWidth() - gap * (count - 1.0f)) / count;
        const auto h = ((float) getHeight() - gap * (float) (rows - 1)) / (float) rows;
        const auto row = index / juce::jmax (1, perRow), column = index % juce::jmax (1, perRow);
        return { (float) column * (w + gap), (float) row * (h + gap) + 1.0f, w, h - 2.0f };
    }

    int indexAt (juce::Point<float> p) const
    {
        for (int i = 0; i < names.size(); ++i)
            if (chipBounds (i).contains (p))
                return i;

        return -1;
    }

    void setHovered (int index)
    {
        if (index != hovered)
        {
            hovered = index;
            repaint();
        }
    }

    juce::Colour accent;
    juce::StringArray names;
    int selected = 0;
    int hovered = -1;
    int rows = 1;
    juce::ParameterAttachment attachment;
};
