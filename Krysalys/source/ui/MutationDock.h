#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include "MutationHelix.h"
#include "ScrollGuard.h"
#include "fables/BloomKnobLookAndFeel.h"
#include "fables/FablesTheme.h"
#include "fables/TubeSelector.h"

// Panneau Mutation (22/10) : l'effet vedette n'a pas de bande dans la colonne des effets. Il vit sous la fleur (en bas de
// la fenêtre compacte, à gauche du bandeau Dry / Wet en Advanced), toujours affiché :
// [ MUTATION (allumer / éteindre en un clic) ] [ EVOLVE ] [ MUTATE ] [ hélice + orbe GENE ].
// Éteint : réglages figés, hélice immobile et grise ; seul le bouton MUTATION reste actif.
class MutationDock : public juce::Component
{
public:
    MutationDock (const Mutation& module, juce::AudioProcessorValueTreeState& apvts)
        : helix (module, apvts),
          evolve (*apvts.getParameter ("mutation_evolve"), Fables::mutation),
          lookAndFeel (Fables::mutation)
    {
        power.setTooltip ("Mutation on / off: the last bar comes back in steps that mutate, generation after generation");
        addAndMakeVisible (power);

        powerAttachment = std::make_unique<juce::ParameterAttachment> (*apvts.getParameter ("mutation_on"),
                                                                        [this] (float value) { setActive (value >= 0.5f); });
        power.onClick = [this] { powerAttachment->setValueAsCompleteGesture (active ? 0.0f : 1.0f); };

        evolve.setTooltip ("Evolve: how often the genome mutates (Off = frozen)");
        addAndMakeVisible (evolve);

        mutate.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        mutate.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        mutate.setLookAndFeel (&lookAndFeel);
        mutate.setRepaintsOnMouseActivity (true);
        mutate.setDoubleClickReturnValue (true, 50.0);
        mutate.setTooltip ("Mutate: how many steps are transformed (0 % = your sound)");
        mutateAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (apvts, "mutation_macro", mutate);
        addAndMakeVisible (mutate);

        addAndMakeVisible (helix);
        powerAttachment->sendInitialUpdate();
    }

    ~MutationDock() override { mutate.setLookAndFeel (nullptr); }

    // Hauteur pour une largeur donnée : une rangée en large, deux rangées (réglages, puis hélice) en étroit.
    static int preferredHeight (int width) noexcept { return width >= wideWidth ? 88 : 150; }

    // Horloge de l'éditeur (lumières à 30 Hz) : niveau audio de Mutation (0..1, lissé).
    void tick (float level, float seconds)
    {
        const auto lit = active ? level : 0.0f;
        helix.tick (lit, seconds);

        if (power.setLevel (lit) | power.advance (seconds))
            repaint (power.getBounds().expanded (60, 30));  // le bouton et son halo

        if (evolve.setLevel (lit) | evolve.advance (seconds))
            evolve.repaint();

        if (lookAndFeel.setLevel (lit))
            mutate.repaint();
    }

    void paint (juce::Graphics& g) override
    {
        // Même surface que les bandes ; allumé, un liseré bleu morpho fait ressortir le panneau.
        const auto b = getLocalBounds().toFloat().reduced (0.5f);
        g.setColour (Fables::panel.withAlpha (0.94f));
        g.fillRoundedRectangle (b, 8.0f);
        g.setColour (juce::Colours::white.withAlpha (0.06f));
        g.drawHorizontalLine ((int) b.getY() + 1, b.getX() + 8.0f, b.getRight() - 8.0f);
        g.setColour (active ? Fables::mutation.withAlpha (0.45f) : juce::Colours::black.withAlpha (0.6f));
        g.drawRoundedRectangle (b, 8.0f, 1.0f);

        // Allumé : halo bleu morpho derrière le bouton MUTATION (dessiné ici, plus large que le bouton).
        if (active)
        {
            const auto p = power.getBounds().toFloat();
            Fables::softGlow (g, p.getCentre(), p.getWidth() * 0.62f, p.getHeight() * 0.9f, Fables::mutation,
                              0.30f + 0.3f * power.getLevel());
        }

        g.setFont (Fables::label (9.0f));
        g.setColour (active ? Fables::inkMuted : Fables::inkOff);
        g.drawText ("EVOLVE", evolveCaption, juce::Justification::centred, false);
        g.drawText ("MUTATE", mutateCaption, juce::Justification::centred, false);
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced (10, 6);
        const bool wide = getWidth() >= wideWidth;
        auto controls = wide ? area : area.removeFromTop (62);

        power.setBounds (controls.removeFromLeft (156).withSizeKeepingCentre (156, 44));
        controls.removeFromLeft (12);

        auto evolveArea = controls.removeFromLeft (evolve.getPreferredWidth());
        evolveCaption = evolveArea.removeFromBottom (12);
        evolve.setBounds (evolveArea.withSizeKeepingCentre (evolveArea.getWidth(), TubeSelector::preferredHeight));
        controls.removeFromLeft (10);

        auto mutateArea = controls.removeFromLeft (64);
        mutateCaption = mutateArea.removeFromBottom (12);
        mutate.setBounds (mutateArea.withSizeKeepingCentre (52, 52));

        if (wide)
        {
            controls.removeFromLeft (10);
            helix.setBounds (controls);
        }
        else
        {
            area.removeFromTop (4);
            helix.setBounds (area);
        }
    }

    MutationHelix& getHelix() noexcept { return helix; }  // tests
    juce::Button& getPowerButton() noexcept { return power; }

private:
    static constexpr int wideWidth = 560;

    // Bouton MUTATION : grande capsule, mini-hélice à gauche ; allumée = pleine lumière bleu morpho qui respire.
    class PowerButton : public juce::Button
    {
    public:
        PowerButton() : juce::Button ("MUTATION") { setMouseCursor (juce::MouseCursor::PointingHandCursor); }

        float getLevel() const noexcept { return level; }

        bool setLevel (float newLevel) noexcept
        {
            const bool changed = std::abs (newLevel - level) > 0.01f;
            level = newLevel;
            return changed;
        }

        bool advance (float seconds) noexcept
        {
            time += seconds;
            return getToggleState();  // la mini-hélice tourne tant que Mutation est allumée
        }

        void paintButton (juce::Graphics& g, bool highlighted, bool down) override
        {
            const auto accent = Fables::mutation;
            const auto b = getLocalBounds().toFloat().reduced (2.0f).translated (0.0f, down ? 0.5f : 0.0f);
            const auto on = getToggleState();
            const auto r = b.getHeight() * 0.5f;

            if (on)
            {
                g.setColour (accent.withAlpha (0.88f));
                g.fillRoundedRectangle (b, r);
                g.setColour (juce::Colours::white.withAlpha (0.25f));
                g.drawRoundedRectangle (b.reduced (1.0f), r, 1.0f);
            }
            else
            {
                g.setColour (highlighted ? Fables::panelRaised.brighter (0.12f) : Fables::panelRaised);
                g.fillRoundedRectangle (b, r);
                g.setColour (accent.withAlpha (highlighted ? 0.7f : 0.45f));
                g.drawRoundedRectangle (b.reduced (0.5f), r, 1.2f);
            }

            // Mini-hélice (deux sinus croisés) à gauche, puis le mot.
            const auto icon = b.withWidth (b.getHeight()).reduced (8.0f, 11.0f).translated (6.0f, 0.0f);
            juce::Path a, c;

            for (int k = 0; k <= 12; ++k)
            {
                const auto u = (float) k / 12.0f;
                const auto x = icon.getX() + u * icon.getWidth();
                const auto y = std::sin (u * juce::MathConstants<float>::twoPi + time * 2.0f) * icon.getHeight() * 0.5f;
                k == 0 ? a.startNewSubPath (x, icon.getCentreY() + y) : a.lineTo (x, icon.getCentreY() + y);
                k == 0 ? c.startNewSubPath (x, icon.getCentreY() - y) : c.lineTo (x, icon.getCentreY() - y);
            }

            const auto ink = on ? Fables::ground : accent.interpolatedWith (Fables::ink, 0.35f);
            g.setColour (ink);
            g.strokePath (a, juce::PathStrokeType (1.4f));
            g.strokePath (c, juce::PathStrokeType (1.4f));

            g.setFont (Fables::title (12.0f));
            g.drawText (getButtonText(), b.withTrimmedLeft (b.getHeight() + 2.0f).withTrimmedRight (10.0f),
                        juce::Justification::centredLeft, false);
        }

    private:
        float level = 0.0f, time = 0.0f;
    };

    void setActive (bool shouldBeActive)
    {
        active = shouldBeActive;
        power.setToggleState (active, juce::dontSendNotification);
        evolve.setEnabled (active);
        mutate.setEnabled (active);
        helix.setEnabled (active);
        repaint();
    }

    MutationHelix helix;
    PowerButton power;
    TubeSelector evolve;
    BloomKnobLookAndFeel lookAndFeel;
    SafeKnob mutate;
    std::unique_ptr<juce::ParameterAttachment> powerAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> mutateAttachment;
    juce::Rectangle<int> evolveCaption, mutateCaption;
    bool active = false;
};
