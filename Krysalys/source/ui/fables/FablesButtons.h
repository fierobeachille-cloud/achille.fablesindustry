#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include "FablesTheme.h"

// Boutons du langage Fables (brief v10).
//   SightButton       : On/Off d'un module. Quatre arcs de visée qui pivotent de 45° pour s'aligner quand on allume.
//                       Couleur de l'effet seule, sans frange (brief v11 §1).
//   PebbleToggle      : bulle « galet » de la barre du haut (bypass, Fables, réglages avancés, dé). Remplace GlyphToggle.
//   PebbleIconButton  : bulle sans état (save, undo, redo). Remplace IconButton dans la barre du haut.
//   PebbleSlot        : bulle A / B. Remplace SlotButton.
//   HudCaption        : étiquette sous un knob : NOM + valeur sur 3 chiffres dans la couleur de l'effet.
//   LetterToggle      : petit bouton rond à lettre (ex. « T » des triolets) ; allumé = rempli de la couleur de l'effet.
//   drawGlassCapsule  : capsule de verre dépoli du nom du preset (TopBar::paintPresetBox).

// Petite animation commune : valeur qui rejoint sa cible (horloge de l'éditeur). Renvoie vrai tant que ça bouge.
struct FablesEase
{
    float value = 0.0f, target = 0.0f;

    bool advance (float seconds, float timeConstant = 0.08f) noexcept
    {
        const auto distance = target - value;

        if (std::abs (distance) < 0.001f)
        {
            value = target;
            return false;
        }

        value += distance * (1.0f - std::exp (-seconds / timeConstant));
        return true;
    }
};

class SightButton : public juce::Button
{
public:
    explicit SightButton (juce::Colour accentColour) : juce::Button ("Power"), accent (accentColour)
    {
        rotation.value = rotation.target = juce::MathConstants<float>::pi * 0.25f;
    }

    bool setLevel (float newLevel) noexcept
    {
        newLevel = juce::jlimit (0.0f, 1.0f, newLevel);
        const bool changed = std::abs (newLevel - level) > 0.01f;
        level = newLevel;
        return changed;
    }

    // Avance la rotation du viseur (horloge de l'éditeur). Renvoie vrai tant qu'il tourne.
    bool advance (float seconds) noexcept
    {
        rotation.target = getToggleState() ? 0.0f : juce::MathConstants<float>::pi * 0.25f;
        return rotation.advance (seconds, 0.09f);
    }

    void paintButton (juce::Graphics& g, bool highlighted, bool) override
    {
        const auto size = (float) juce::jmin (getWidth(), getHeight());
        const auto unit = size / 40.0f;  // dessin d'origine dans un carré de 40
        const auto centre = getLocalBounds().toFloat().getCentre();
        const bool on = getToggleState();

        rotation.target = on ? 0.0f : juce::MathConstants<float>::pi * 0.25f;

        if (! animated)
            rotation.value = rotation.target;  // sans horloge : pas d'animation, état juste

        // Contour des arcs, épaissi une fois par taille et par angle (il ne change que pendant la rotation) :
        // ensuite on le remplit (lumière + franges) au lieu de le tracer trois fois à chaque image.
        if (! juce::exactlyEqual (size, outlineSize) || ! juce::exactlyEqual (rotation.value, outlineRotation))
        {
            juce::Path sight;
            constexpr float arcHalf = juce::MathConstants<float>::pi * 40.0f / 180.0f;

            for (int quadrant = 0; quadrant < 4; ++quadrant)
            {
                const auto a = juce::MathConstants<float>::halfPi * (float) quadrant;
                sight.addCentredArc (0.0f, 0.0f, 17.0f * unit, 17.0f * unit, 0.0f, a - arcHalf, a + arcHalf, true);
                sight.startNewSubPath (juce::Point<float> (0.0f, 0.0f).getPointOnCircumference (9.0f * unit, a));
                sight.lineTo (juce::Point<float> (0.0f, 0.0f).getPointOnCircumference (13.0f * unit, a));
            }

            sight.applyTransform (juce::AffineTransform::rotation (rotation.value).translated (centre));
            const juce::PathStrokeType stroke (juce::jmax (1.2f, 1.6f * unit), juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
            outline.clear();
            stroke.createStrokedPath (outline, sight);
            outlineSize = size;
            outlineRotation = rotation.value;
        }

        if (on)
        {
            // Couleur de l'effet seule (brief v11 §1) ; le son fait respirer son intensité.
            g.setColour (accent.withAlpha (0.8f + 0.2f * level));
            g.fillPath (outline);
        }
        else
        {
            g.setColour (highlighted ? juce::Colour (0xff7a8190) : juce::Colour (0xff4c525e));
            g.fillPath (outline);
        }

        const auto coreSize = 5.2f * unit;

        if (on)
            Fables::softGlow (g, centre, coreSize * 2.2f, coreSize * 2.2f, accent, 0.35f + 0.4f * level);

        g.setColour (on ? juce::Colours::white : juce::Colour (0xff2a2e36));
        g.fillEllipse (juce::Rectangle<float> (coreSize, coreSize).withCentre (centre));
    }

    // L'éditeur appelle advance() à chaque frame : l'animation est alors active.
    void enableAnimation() noexcept { animated = true; }

private:
    juce::Colour accent;
    float level = 0.0f;
    FablesEase rotation;
    bool animated = false;
    juce::Path outline;
    float outlineSize = -1.0f, outlineRotation = -1.0f;
};

namespace Fables
{
    // Corps commun des bulles : ombre, galet éclairé du haut à gauche, grain, liseré.
    inline void drawPebble (juce::Graphics& g, const juce::Path& shape, juce::Rectangle<float> bounds, bool on, juce::Colour accent, float level)
    {
        softGlow (g, bounds.getCentre().translated (0.0f, bounds.getHeight() * 0.32f), bounds.getWidth() * 0.55f, bounds.getHeight() * 0.5f,
                  on ? accent : juce::Colours::black, on ? 0.35f + 0.25f * level : 0.65f);

        juce::ColourGradient body (juce::Colour (0xff343841), bounds.getX() + bounds.getWidth() * 0.34f, bounds.getY() + bounds.getHeight() * 0.28f,
                                   juce::Colour (0xff1b1d23), bounds.getRight(), bounds.getBottom(), true);
        g.setGradientFill (body);
        g.fillPath (shape);

        if (on)
        {
            // Lumière qui monte par en dessous.
            juce::ColourGradient light (accent.withAlpha (0.55f + 0.2f * level), bounds.getCentreX(), bounds.getBottom() + bounds.getHeight() * 0.2f,
                                        accent.withAlpha (0.0f), bounds.getCentreX(), bounds.getY() + bounds.getHeight() * 0.2f, false);
            g.setGradientFill (light);
            g.fillPath (shape);
        }

        fillGrain (g, shape, 0.08f);

        juce::ColourGradient rim (juce::Colours::white.withAlpha (on ? 0.12f : 0.08f), bounds.getCentreX(), bounds.getY(),
                                  juce::Colours::transparentWhite, bounds.getCentreX(), bounds.getY() + bounds.getHeight() * 0.4f, false);
        g.setGradientFill (rim);
        g.strokePath (shape, juce::PathStrokeType (1.0f));
        g.setColour (juce::Colours::black.withAlpha (0.5f));
        g.strokePath (shape, juce::PathStrokeType (1.0f), juce::AffineTransform::translation (0.0f, 0.5f));
    }

    inline juce::Path pebbleShape (juce::Rectangle<float> b, bool round)
    {
        juce::Path p;

        if (round)
            p.addEllipse (b.withSizeKeepingCentre (juce::jmin (b.getWidth(), b.getHeight()), juce::jmin (b.getWidth(), b.getHeight())));
        else
            p.addRoundedRectangle (b, b.getHeight() * 0.5f);

        return p;
    }

    // Capsule de verre dépoli (nom du preset). À appeler dans TopBar::paintPresetBox à la place de la boîte actuelle.
    inline void drawGlassCapsule (juce::Graphics& g, juce::Rectangle<float> b)
    {
        juce::Path shape;
        shape.addRoundedRectangle (b, b.getHeight() * 0.5f);
        softGlow (g, b.getCentre().translated (0.0f, b.getHeight() * 0.3f), b.getWidth() * 0.5f, b.getHeight() * 0.6f, juce::Colours::black, 0.6f);
        g.setColour (juce::Colour (0xff14161b));
        g.fillPath (shape);
        juce::ColourGradient sheen (juce::Colours::white.withAlpha (0.06f), b.getCentreX(), b.getY(),
                                    juce::Colours::white.withAlpha (0.02f), b.getCentreX(), b.getBottom(), false);
        g.setGradientFill (sheen);
        g.fillPath (shape);
        fillGrain (g, shape, 0.06f);
        g.setColour (juce::Colours::white.withAlpha (0.1f));
        g.drawLine (b.getX() + b.getHeight() * 0.5f, b.getY() + 0.5f, b.getRight() - b.getHeight() * 0.5f, b.getY() + 0.5f, 1.0f);
        g.setColour (juce::Colours::black.withAlpha (0.5f));
        g.strokePath (shape, juce::PathStrokeType (1.0f));
    }
}

class PebbleToggle : public juce::Button
{
public:
    PebbleToggle (const juce::String& name, juce::Path glyphPath, juce::Colour accentColour, bool filledGlyph = false)
        : juce::Button (name), glyph (std::move (glyphPath)), accent (accentColour), filled (filledGlyph)
    {
        setClickingTogglesState (true);
    }

    void setCaption (const juce::String& captionText) { caption = captionText; repaint(); }

    void paintButton (juce::Graphics& g, bool highlighted, bool down) override
    {
        const bool on = getToggleState();
        const auto b = getLocalBounds().toFloat().reduced (3.0f, 6.0f).translated (0.0f, down ? 1.0f : 0.0f);
        const bool round = caption.isEmpty();
        const auto shapeBounds = round ? b.withSizeKeepingCentre (juce::jmin (b.getWidth(), b.getHeight()), juce::jmin (b.getWidth(), b.getHeight())) : b;
        Fables::drawPebble (g, Fables::pebbleShape (shapeBounds, round), shapeBounds, on, accent, 0.0f);

        auto content = shapeBounds.reduced (round ? 0.0f : shapeBounds.getHeight() * 0.3f, 0.0f);
        auto iconArea = round ? content : content.removeFromLeft (content.getHeight() * 0.9f);
        const auto colour = on ? juce::Colours::white : (highlighted ? juce::Colour (0xffd2d6de) : juce::Colour (0xff7c8391));

        auto p = glyph;
        p.applyTransform (p.getTransformToScaleToFit (iconArea.reduced (iconArea.getHeight() * 0.3f), true));
        g.setColour (colour);

        if (filled)
            g.fillPath (p);
        else
            g.strokePath (p, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        if (caption.isNotEmpty())
        {
            g.setFont (Fables::label (10.0f).withKerningFactor (0.08f));
            g.drawFittedText (caption, content.withTrimmedLeft (4.0f).toNearestInt(), juce::Justification::centredLeft, 1, 0.85f);
        }
    }

private:
    juce::Path glyph;
    juce::Colour accent;
    bool filled;
    juce::String caption;
};

class PebbleIconButton : public juce::Button
{
public:
    PebbleIconButton (const juce::String& name, juce::Path iconPath) : juce::Button (name), icon (std::move (iconPath)) {}

    void paintButton (juce::Graphics& g, bool highlighted, bool down) override
    {
        const auto b = getLocalBounds().toFloat().reduced (3.0f, 6.0f).translated (0.0f, down ? 1.0f : 0.0f);
        const auto disc = b.withSizeKeepingCentre (juce::jmin (b.getWidth(), b.getHeight()), juce::jmin (b.getWidth(), b.getHeight()));
        Fables::drawPebble (g, Fables::pebbleShape (disc, true), disc, false, Fables::chorus, 0.0f);

        auto p = icon;
        p.applyTransform (p.getTransformToScaleToFit (disc.reduced (disc.getHeight() * 0.3f), true));
        g.setColour (! isEnabled() ? Fables::inkOff.withAlpha (0.5f) : (highlighted || down ? juce::Colour (0xffd2d6de) : juce::Colour (0xff7c8391)));
        g.strokePath (p, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

private:
    juce::Path icon;
};

class PebbleSlot : public juce::Button
{
public:
    explicit PebbleSlot (const juce::String& slotName, juce::Colour accentColour = Fables::chorus) : juce::Button (slotName), accent (accentColour) {}

    void paintButton (juce::Graphics& g, bool highlighted, bool) override
    {
        const bool on = getToggleState();
        const auto b = getLocalBounds().toFloat().reduced (3.0f, 6.0f);
        const auto disc = b.withSizeKeepingCentre (juce::jmin (b.getWidth(), b.getHeight()), juce::jmin (b.getWidth(), b.getHeight()));
        Fables::drawPebble (g, Fables::pebbleShape (disc, true), disc, on, accent, 0.0f);
        g.setColour (on ? juce::Colours::white : (highlighted ? juce::Colour (0xffd2d6de) : juce::Colour (0xff7c8391)));
        g.setFont (Fables::title (12.0f));
        g.drawText (getButtonText(), disc, juce::Justification::centred, false);
    }

private:
    juce::Colour accent;
};

class HudCaption : public juce::Component
{
public:
    HudCaption() { setInterceptsMouseClicks (false, false); }

    void setName (const juce::String& newName) { name = newName.toUpperCase(); repaint(); }
    void setAccent (juce::Colour newAccent) { accent = newAccent; repaint(); }

    // Valeur 0..1 affichée sur 3 chiffres (070). Sans valeur : nom seul.
    void setValue (float normalised)
    {
        const auto text = juce::String (juce::roundToInt (juce::jlimit (0.0f, 1.0f, normalised) * 100.0f)).paddedLeft ('0', 3);

        if (text != valueText)
        {
            valueText = text;
            repaint();
        }
    }

    void setDimmed (bool shouldBeDimmed) { dimmed = shouldBeDimmed; repaint(); }

    void paint (juce::Graphics& g) override
    {
        const auto font = Fables::label (10.0f);
        g.setFont (font);
        const auto nameWidth = (float) juce::GlyphArrangement::getStringWidthInt (font, name);
        const auto valueWidth = valueText.isEmpty() ? 0.0f : (float) juce::GlyphArrangement::getStringWidthInt (font, valueText) + 6.0f;
        auto area = getLocalBounds().toFloat().withSizeKeepingCentre (nameWidth + valueWidth + 2.0f, (float) getHeight());

        g.setColour (dimmed ? Fables::inkOff : Fables::inkMuted);
        g.drawText (name, area.removeFromLeft (nameWidth + 1.0f), juce::Justification::centredLeft, false);

        if (valueText.isNotEmpty())
        {
            g.setColour (dimmed ? Fables::inkOff : accent);
            g.drawText (valueText, area, juce::Justification::centredRight, false);
        }
    }

private:
    juce::String name, valueText;
    juce::Colour accent = Fables::chorus;
    bool dimmed = false;
};

class LetterToggle : public juce::Button
{
public:
    LetterToggle (const juce::String& letter, juce::Colour accentColour) : juce::Button (letter), accent (accentColour)
    {
        setClickingTogglesState (true);
    }

    void paintButton (juce::Graphics& g, bool highlighted, bool down) override
    {
        const auto size = (float) juce::jmin (getWidth(), getHeight()) - 6.0f;
        const auto disc = getLocalBounds().toFloat().withSizeKeepingCentre (size, size).translated (0.0f, down ? 0.5f : 0.0f);
        const bool on = getToggleState(), enabled = isEnabled();

        if (on && enabled)
        {
            Fables::softGlow (g, disc.getCentre(), size * 0.9f, size * 0.9f, accent, 0.35f);
            g.setColour (accent);
            g.fillEllipse (disc);
            g.setColour (Fables::ground);
        }
        else
        {
            g.setColour (on ? Fables::inkMuted : (highlighted && enabled ? Fables::inkMuted : Fables::inkOff));
            g.drawEllipse (disc.reduced (0.5f), 1.2f);
            g.setColour (enabled ? (highlighted ? Fables::ink : Fables::inkMuted) : Fables::inkOff);
        }

        g.setFont (Fables::title (11.0f));
        g.drawText (getButtonText(), disc, juce::Justification::centred, false);
    }

private:
    juce::Colour accent;
};

// Bouton pilule à texte de l'écran principal (v14 Scatter) : allumé dans la couleur de l'effet (CHAOS), ou bouton
// d'action qui s'éclaire au clic (RANDOMIZE).
class PillButton : public juce::Button
{
public:
    PillButton (const juce::String& text, juce::Colour accentColour) : juce::Button (text), accent (accentColour)
    {
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
    }

    void paintButton (juce::Graphics& g, bool highlighted, bool down) override
    {
        const auto b = getLocalBounds().toFloat().reduced (1.0f, 3.0f).translated (0.0f, down ? 0.5f : 0.0f);
        const bool lit = (getToggleState() || down) && isEnabled();

        if (lit)
        {
            Fables::softGlow (g, b.getCentre(), b.getWidth() * 0.55f, b.getHeight(), accent, 0.3f);
            g.setColour (accent.withAlpha (0.85f));
            g.fillRoundedRectangle (b, b.getHeight() * 0.5f);
        }

        if (tinted && ! lit)
        {
            g.setColour (accent.withAlpha (highlighted ? 0.22f : 0.12f));
            g.fillRoundedRectangle (b, b.getHeight() * 0.5f);
        }

        g.setColour (lit || tinted ? accent : (highlighted && isEnabled() ? Fables::inkMuted : Fables::inkOff));
        g.drawRoundedRectangle (b.reduced (0.5f), b.getHeight() * 0.5f, 1.2f);
        g.setFont (Fables::label (10.0f).withKerningFactor (0.12f));
        g.setColour (lit ? Fables::ground
                         : tinted ? (highlighted ? accent.brighter (0.3f) : accent)
                                  : (isEnabled() ? (highlighted ? Fables::ink : Fables::inkMuted) : Fables::inkOff));
        g.drawText (getButtonText(), b, juce::Justification::centred, false);
    }

    // Toujours teinté de sa couleur (bouton FLIP de la barre du haut, v15) : il doit se voir sans être allumé.
    void setTinted (bool shouldBeTinted) { tinted = shouldBeTinted; repaint(); }

private:
    juce::Colour accent;
    bool tinted = false;
};

// Les boutons à lettre d'une rangée de choix (T, D...), reliés à leurs paramètres. Plusieurs = exclusifs : en allumer
// un éteint les autres (un pointé n'est pas un triolet). L'exclusivité ne joue que sur un clic : l'hôte (automation)
// met à jour les boutons sans déclencher onClick, et les lambdas ne retiennent que des objets alloués (la rangée peut
// être déplacée dans un vecteur).
struct LetterToggleRow
{
    struct Entry
    {
        std::unique_ptr<LetterToggle> button;
        std::unique_ptr<juce::ParameterAttachment> attachment;
    };

    std::vector<Entry> entries;

    template <typename ToggleList>
    void create (const ToggleList& toggles, juce::AudioProcessorValueTreeState& apvts, juce::Colour colour, juce::Component& parent)
    {
        for (const auto& toggle : toggles)
        {
            auto* parameter = apvts.getParameter (toggle.paramId);

            if (parameter == nullptr)
                continue;

            Entry entry;
            entry.button = std::make_unique<LetterToggle> (toggle.letter, colour);
            entry.button->setTooltip (toggle.tooltip);
            auto* button = entry.button.get();
            entry.attachment = std::make_unique<juce::ParameterAttachment> (*parameter, [button] (float value)
                                                                            { button->setToggleState (value >= 0.5f, juce::dontSendNotification); });
            parent.addAndMakeVisible (*button);
            entries.push_back (std::move (entry));
        }

        std::vector<juce::ParameterAttachment*> attachments;

        for (auto& entry : entries)
            attachments.push_back (entry.attachment.get());

        for (auto& entry : entries)
        {
            auto* button = entry.button.get();
            auto* own = entry.attachment.get();
            button->onClick = [button, own, attachments]
            {
                const auto on = button->getToggleState();
                own->setValueAsCompleteGesture (on ? 1.0f : 0.0f);

                if (on)
                    for (auto* other : attachments)
                        if (other != own)
                            other->setValueAsCompleteGesture (0.0f);
            };

            entry.attachment->sendInitialUpdate();
        }
    }

    void setEnabled (bool enabled)
    {
        for (auto& entry : entries)
            entry.button->setEnabled (enabled);
    }

    // Place les boutons à droite de la rangée (30 px chacun), centrés en hauteur (sur la capsule du sélecteur « tube »).
    juce::Rectangle<int> layout (juce::Rectangle<int> row)
    {
        for (auto it = entries.rbegin(); it != entries.rend(); ++it)
            it->button->setBounds (row.removeFromRight (30).withSizeKeepingCentre (30, 26));

        return row;
    }
};

