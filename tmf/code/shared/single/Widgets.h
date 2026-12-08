#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include "Theme.h"

// Éléments d'interface communs aux plugins seuls : bouton rotatif (grand ou petit), barre de preset, boutons pilule,
// en-tête et pied (logo The Mix). Tout est dessiné en vectoriel : net à toutes les tailles de fenêtre.
namespace Mix
{
    class Look : public juce::LookAndFeel_V4
    {
        ResourcesPtr resources;   // tient polices, grain et logo tant que la fenêtre est ouverte

    public:
        Look()
        {
            setColour (juce::PopupMenu::backgroundColourId, panel);
            setColour (juce::PopupMenu::textColourId, ink);
            setColour (juce::PopupMenu::highlightedBackgroundColourId, violet);
            setColour (juce::TooltipWindow::backgroundColourId, panel);
            setColour (juce::TooltipWindow::textColourId, ink);
        }

        juce::Font getPopupMenuFont() override { return Fonts::text (15.0f, 500); }

        // Anneau de graduations + disque. Le grand bouton (propriété "big") a une matière aluminium sombre ;
        // les graduations s'allument en violet jusqu'à la valeur, la dernière en lime (ce qui bouge).
        void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float start, float end, juce::Slider& s) override
        {
            const bool big = (bool) s.getProperties().getWithDefault ("big", false);
            const bool bipolar = (bool) s.getProperties().getWithDefault ("bipolar", false);
            const auto area = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (2.0f);
            const auto size = juce::jmin (area.getWidth(), area.getHeight());
            const auto c = area.getCentre();
            const auto rOuter = size * 0.5f;
            const auto rTick0 = rOuter * (big ? 0.84f : 0.80f);
            const auto rDisc = rOuter * (big ? 0.72f : 0.66f);
            const int ticks = big ? 41 : 25;
            const auto enabled = s.isEnabled();

            for (int i = 0; i < ticks; ++i)
            {
                const auto t = (float) i / (float) (ticks - 1);
                const auto a = start + t * (end - start);
                const bool on = bipolar ? ((t >= juce::jmin (0.5f, pos) - 0.001f) && (t <= juce::jmax (0.5f, pos) + 0.001f) && std::abs (pos - 0.5f) > 0.01f)
                                        : (t <= pos + 0.001f && pos > 0.001f);
                const bool head = on && std::abs (t - pos) < 0.5f / (float) (ticks - 1);
                g.setColour (! enabled ? off.withAlpha (0.4f) : head ? lime : on ? violet2.brighter (0.25f) : line.brighter (0.25f));
                const auto r1 = rOuter * ((i % 5 == 0 && big) ? 1.0f : 0.95f);
                juce::Line<float> l (c.getPointOnCircumference (rTick0, a), c.getPointOnCircumference (r1, a));
                g.drawLine (l, big ? 2.2f : 1.6f);
            }

            // Disque : dégradé radial (aluminium sombre), liseré, ombre portée.
            const auto disc = juce::Rectangle<float> (rDisc * 2.0f, rDisc * 2.0f).withCentre (c);
            g.setColour (juce::Colours::black.withAlpha (0.55f));
            g.fillEllipse (disc.translated (0.0f, rDisc * 0.08f).expanded (rDisc * 0.04f));
            juce::ColourGradient grad (juce::Colour (0xff3a3a40), c.translated (-rDisc * 0.35f, -rDisc * 0.45f),
                                       juce::Colour (0xff121214), c.translated (rDisc * 0.5f, rDisc * 0.6f), true);
            if (big)
                grad.addColour (0.55, juce::Colour (0xff222226));
            g.setGradientFill (grad);
            g.fillEllipse (disc);
            g.setColour (juce::Colours::white.withAlpha (0.10f));
            g.drawEllipse (disc.reduced (0.5f), 1.0f);

            if (big)
            {
                // Stries concentriques légères (usinage).
                for (int k = 1; k < 9; ++k)
                {
                    g.setColour (juce::Colours::white.withAlpha (0.018f + 0.006f * (float) (k % 3)));
                    g.drawEllipse (disc.reduced (rDisc * 0.1f * (float) k), 0.8f);
                }
            }

            // Index.
            const auto a = start + pos * (end - start);
            g.setColour (enabled ? white : off);
            juce::Line<float> idx (c.getPointOnCircumference (rDisc * 0.38f, a), c.getPointOnCircumference (rDisc * 0.86f, a));
            g.drawLine (idx, big ? 3.0f : 2.2f);
        }

        void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down) override
        {
            const auto r = b.getLocalBounds().toFloat().reduced (1.0f);
            const bool on = b.getToggleState();
            const auto radius = juce::jmin (r.getHeight() * 0.5f, 10.0f);
            if (on)
            {
                g.setColour (violet2);
                g.fillRoundedRectangle (r, radius);
            }
            else
            {
                g.setColour (over ? raised.brighter (0.1f) : raised);
                g.fillRoundedRectangle (r, radius);
                g.setColour (down ? violet2 : line.brighter (0.2f));
                g.drawRoundedRectangle (r, radius, 1.2f);
            }
        }

        void drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool) override
        {
            g.setColour (b.getToggleState() ? white : (b.isEnabled() ? ink : off));
            g.setFont (Fonts::label (juce::jmin (15.0f, (float) b.getHeight() * 0.56f)));
            g.drawText (b.getButtonText().toUpperCase(), b.getLocalBounds(), juce::Justification::centred);
        }
    };

    // Bouton rotatif relié à un paramètre, avec étiquette (en capitales) et valeur sous le disque.
    class Knob : public juce::Component
    {
    public:
        Knob (juce::AudioProcessorValueTreeState& state, const juce::String& paramId, const juce::String& labelText, bool isBig = false)
            : label (labelText.toUpperCase()), big (isBig)
        {
            slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
            slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
            slider.setRotaryParameters (juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
            slider.getProperties().set ("big", isBig);
            slider.setMouseDragSensitivity (isBig ? 260 : 200);
            slider.setVelocityBasedMode (false);
            if (auto* p = state.getParameter (paramId))
            {
                param = p;
                const auto& range = state.getParameterRange (paramId);
                slider.getProperties().set ("bipolar", range.start < 0.0f && range.end > 0.0f);
                attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (state, paramId, slider);
                slider.setDoubleClickReturnValue (true, (double) range.convertFrom0to1 (p->getDefaultValue()));
            }
            slider.onValueChange = [this] { repaint(); };
            addAndMakeVisible (slider);
        }

        void resized() override
        {
            auto r = getLocalBounds();
            const auto textH = big ? 0 : 30;
            r.removeFromBottom (textH);
            slider.setBounds (r);
        }

        void paint (juce::Graphics& g) override
        {
            if (big)
                return;
            auto r = getLocalBounds().removeFromBottom (30);
            g.setColour (muted);
            g.setFont (Fonts::label (12.5f));
            g.drawText (label, r.removeFromTop (14), juce::Justification::centred);
            g.setColour (white);
            g.setFont (Fonts::text (13.5f, 600));
            g.drawText (valueText(), r, juce::Justification::centred);
        }

        juce::String valueText() const { return param != nullptr ? param->getCurrentValueAsText() : juce::String(); }
        juce::Slider& getSlider() noexcept { return slider; }

    private:
        juce::Slider slider;
        juce::String label;
        bool big = false;
        juce::RangedAudioParameter* param = nullptr;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
    };

    // Barre de preset : flèches, nom en très grand, points (un par preset). Le nom est fourni par le plugin.
    class PresetBar : public juce::Component
    {
    public:
        std::function<void (int)> onStep;         // -1 / +1
        std::function<void()> onNameClicked;      // menu de tous les presets

        PresetBar()
        {
            for (auto* b : { &prev, &next })
            {
                addAndMakeVisible (*b);
                b->setMouseCursor (juce::MouseCursor::PointingHandCursor);
            }
            prev.onClick = [this] { if (onStep) onStep (-1); };
            next.onClick = [this] { if (onStep) onStep (+1); };
        }

        void setPreset (const juce::String& name, int index, int count, bool modified)
        {
            if (name == presetName && index == presetIndex && count == presetCount && modified == isModified)
                return;
            presetName = name;
            presetIndex = index;
            presetCount = count;
            isModified = modified;
            repaint();
        }

        void resized() override
        {
            auto r = getLocalBounds().withTrimmedBottom (14);
            prev.setBounds (r.removeFromLeft (34));
            next.setBounds (r.removeFromRight (34));
        }

        void paint (juce::Graphics& g) override
        {
            auto r = getLocalBounds();
            auto dots = r.removeFromBottom (14);
            auto nameArea = r.reduced (36, 0);
            auto text = presetName.toUpperCase();
            auto size = (float) nameArea.getHeight() * 0.92f;
            auto font = Fonts::title (size);
            while (juce::GlyphArrangement::getStringWidth (font, text) > (float) nameArea.getWidth() && size > 14.0f)
                font = Fonts::title (size -= 2.0f);
            g.setColour (white);
            g.setFont (font);
            g.drawText (text, nameArea, juce::Justification::centred);
            if (isModified)
            {
                g.setColour (lime);
                const auto w = juce::GlyphArrangement::getStringWidth (font, text);
                g.fillEllipse ((float) nameArea.getCentreX() + w * 0.5f + 4.0f, (float) nameArea.getY() + size * 0.18f, 6.0f, 6.0f);
            }

            if (presetCount > 1)
            {
                const float d = 5.0f, gap = 7.0f;
                auto x = (float) dots.getCentreX() - (float) presetCount * (d + gap) * 0.5f + gap * 0.5f;
                for (int i = 0; i < presetCount; ++i, x += d + gap)
                {
                    g.setColour (i == presetIndex ? white : off);
                    g.fillEllipse (x, (float) dots.getCentreY() - d * 0.5f, d, d);
                }
            }
        }

        void mouseUp (const juce::MouseEvent& e) override
        {
            if (onNameClicked && getLocalBounds().reduced (36, 0).contains (e.getPosition()))
                onNameClicked();
        }

    private:
        struct Arrow : public juce::Button
        {
            explicit Arrow (bool leftSide) : juce::Button (leftSide ? "Preset précédent" : "Preset suivant"), left (leftSide) {}
            void paintButton (juce::Graphics& g, bool over, bool down) override
            {
                auto r = getLocalBounds().toFloat().withSizeKeepingCentre (14.0f, 22.0f);
                juce::Path p;
                if (left) { p.startNewSubPath (r.getRight(), r.getY()); p.lineTo (r.getX(), r.getCentreY()); p.lineTo (r.getRight(), r.getBottom()); }
                else      { p.startNewSubPath (r.getX(), r.getY()); p.lineTo (r.getRight(), r.getCentreY()); p.lineTo (r.getX(), r.getBottom()); }
                g.setColour (down ? lime : over ? white : muted);
                g.strokePath (p, juce::PathStrokeType (2.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            }
            bool left;
        };

        Arrow prev { true }, next { false };
        juce::String presetName;
        int presetIndex = 0, presetCount = 0;
        bool isModified = false;
    };

    // Fond commun : noir, léger halo violet en bas, grain. Cadre de la fenêtre.
    inline void paintBackground (juce::Graphics& g, juce::Rectangle<int> area)
    {
        g.fillAll (ground);
        juce::ColourGradient glow (violet3.withAlpha (0.55f), (float) area.getCentreX(), (float) area.getBottom() + (float) area.getHeight() * 0.15f,
                                   ground.withAlpha (0.0f), (float) area.getCentreX(), (float) area.getY() + (float) area.getHeight() * 0.35f, true);
        g.setGradientFill (glow);
        g.fillRect (area);
    }

    // En-tête : nom du plugin à gauche (Big Shoulders), « FABLES AUDIO » à droite.
    inline void paintHeader (juce::Graphics& g, juce::Rectangle<int> r, const juce::String& pluginName)
    {
        g.setColour (white);
        g.setFont (Fonts::label (17.0f));
        g.drawText (pluginName.toUpperCase(), r, juce::Justification::centredLeft);
        g.setColour (muted);
        g.setFont (Fonts::label (12.5f));
        g.drawText ("FABLES AUDIO", r, juce::Justification::centredRight);
    }
}
