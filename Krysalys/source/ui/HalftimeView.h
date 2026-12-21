#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include "../dsp/modules/Halftime.h"
#include "../dsp/ParamFormat.h"
#include "Glyphs.h"
#include "Theme.h"

// Vue propre du halftime (réglages avancés, brief v9 §10) :
//   - la boucle en cours : forme d'onde du segment capturé (points LED) et tête de lecture qui avance au ralenti ;
//   - au milieu, un gros bouton rond pour enclencher l'effet en live (Engage, automatisable) ; en mode Hold,
//     l'effet n'est actif que tant qu'on appuie ;
//   - le curseur Band à deux poignées (Low cut / High cut) est un composant à part (HalftimeBandSlider), rangé dans
//     le groupe SOUND de la fenêtre avancée (brief v11 §5).
class HalftimeView : public juce::Component,
                     private juce::Timer
{
public:
    HalftimeView (Halftime& module, juce::AudioProcessorValueTreeState& apvts, juce::Colour accentColour)
        : halftime (module), accent (accentColour),
          engageButton (apvts, accentColour)
    {
        addAndMakeVisible (engageButton);
    }

    void visibilityChanged() override
    {
        if (isVisible())
            startTimerHz (30);
        else
            stopTimer();
    }

    void resized() override
    {
        display = getLocalBounds().withTrimmedBottom (6);
        engageButton.setBounds (display.withSizeKeepingCentre (56, 56));
    }

    void paint (juce::Graphics& g) override
    {
        const auto box = display.toFloat();
        g.setColour (Theme::background);
        g.fillRoundedRectangle (box, 6.0f);
        g.setColour (Theme::grid.brighter (0.2f));
        g.drawRoundedRectangle (box.reduced (0.5f), 6.0f, 1.0f);

        // Forme d'onde du segment : colonnes de points LED, plus vives là où la tête est déjà passée.
        const auto inner = box.reduced (10.0f, 8.0f);
        const auto playhead = halftime.getPlayhead();
        const auto engaged = halftime.getEngageLevel();
        const auto columnWidth = inner.getWidth() / (float) Halftime::numPeaks;
        constexpr float dot = 2.0f, step = 4.0f;
        juce::RectangleList<float> played, ahead;

        for (int i = 0; i < Halftime::numPeaks; ++i)
        {
            const auto level = std::sqrt (juce::jlimit (0.0f, 1.0f, halftime.getPeak (i)));
            const auto half = level * inner.getHeight() * 0.5f;
            const auto x = inner.getX() + ((float) i + 0.5f) * columnWidth;
            auto& list = (float) i / (float) Halftime::numPeaks < playhead ? played : ahead;

            for (auto y = 0.0f; y <= half; y += step)
            {
                list.addWithoutMerging ({ x - dot * 0.5f, inner.getCentreY() - y - dot * 0.5f, dot, dot });

                if (y > 0.0f)
                    list.addWithoutMerging ({ x - dot * 0.5f, inner.getCentreY() + y - dot * 0.5f, dot, dot });
            }
        }

        g.setColour (accent.withAlpha (0.25f + 0.2f * engaged));
        g.fillRectList (ahead);
        g.setColour (accent.brighter (0.4f).withAlpha (0.55f + 0.45f * engaged));
        g.fillRectList (played);

        // Tête de lecture.
        const auto x = inner.getX() + playhead * inner.getWidth();
        g.setColour (Theme::text.withAlpha (0.35f + 0.65f * engaged));
        g.fillRect (x - 0.75f, inner.getY(), 1.5f, inner.getHeight());

        g.setColour (Theme::textDim);
        g.setFont (Theme::font (9.0f));
        g.drawText ("LOOP", box.reduced (10.0f, 6.0f), juce::Justification::topLeft, false);
    }

private:

    void timerCallback() override
    {
        if (isShowing())
            repaint (display);
    }

    // Gros bouton rond : clic = enclencher / déclencher ; en mode Hold, actif seulement pendant l'appui.
    struct EngageButton : public juce::Component,
                          public juce::SettableTooltipClient
    {
        EngageButton (juce::AudioProcessorValueTreeState& apvts, juce::Colour accentColour)
            : accent (accentColour),
              trigger (apvts.getRawParameterValue ("halftime_trigger")),
              attachment (*apvts.getParameter ("halftime_engage"), [this] (float value) { engaged = value >= 0.5f; repaint(); })
        {
            setTooltip ("Engage: switch the half-time in and out live (Fade In / Fade Out). In Hold mode, only while pressed.");
            setMouseCursor (juce::MouseCursor::PointingHandCursor);
            setRepaintsOnMouseActivity (true);
            attachment.sendInitialUpdate();
        }

        bool isHold() const { return trigger != nullptr && trigger->load() >= 0.5f; }

        void mouseDown (const juce::MouseEvent&) override
        {
            if (! isEnabled())
                return;

            if (isHold())
            {
                attachment.beginGesture();
                attachment.setValueAsPartOfGesture (1.0f);
            }
            else
            {
                attachment.setValueAsCompleteGesture (engaged ? 0.0f : 1.0f);
            }
        }

        void mouseUp (const juce::MouseEvent&) override
        {
            if (isEnabled() && isHold())
            {
                attachment.setValueAsPartOfGesture (0.0f);
                attachment.endGesture();
            }
        }

        void paint (juce::Graphics& g) override
        {
            const auto b = getLocalBounds().toFloat().reduced (3.0f);
            const auto hot = isMouseOverOrDragging();

            if (engaged)
            {
                g.setColour (accent.withAlpha (0.25f));
                g.fillEllipse (b.expanded (2.0f));
            }

            juce::ColourGradient body (engaged ? accent.brighter (0.3f) : Theme::panel.brighter (0.15f), b.getCentre(),
                                       engaged ? accent.darker (0.4f) : Theme::panel, b.getCentre().translated (0.0f, b.getHeight() * 0.5f), true);
            g.setGradientFill (body);
            g.fillEllipse (b);
            g.setColour (engaged ? accent.brighter (0.6f) : Theme::grid.brighter (hot ? 1.2f : 0.6f));
            g.drawEllipse (b.reduced (0.5f), hot ? 1.8f : 1.2f);

            auto glyph = Glyphs::power();
            glyph.applyTransform (glyph.getTransformToScaleToFit (b.reduced (b.getWidth() * 0.3f), true));
            g.setColour (engaged ? Theme::background : Theme::text.withAlpha (0.8f));
            g.strokePath (glyph, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

            if (isHold())
            {
                g.setFont (Theme::font (9.0f));
                g.setColour (Theme::textDim);
                g.drawText ("HOLD", getLocalBounds().removeFromBottom (12).toFloat(), juce::Justification::centred, false);
            }
        }

        juce::Colour accent;
        std::atomic<float>* trigger = nullptr;
        juce::ParameterAttachment attachment;
        bool engaged = true;
    };

    Halftime& halftime;
    juce::Colour accent;
    EngageButton engageButton;
    juce::Rectangle<int> display;
};

// Curseur à deux poignées : Low cut (passe-haut) et High cut (passe-bas), échelle logarithmique 20 Hz - 20 kHz.
struct HalftimeBandSlider : public juce::Component,
                        public juce::SettableTooltipClient
{
    HalftimeBandSlider (juce::AudioProcessorValueTreeState& apvts, juce::Colour accentColour)
        : accent (accentColour),
          lowParameter (*apvts.getParameter ("halftime_lowcut")),
          highParameter (*apvts.getParameter ("halftime_highcut")),
          low (lowParameter, [this] (float value) { lowHz = value; repaint(); }),
          high (highParameter, [this] (float value) { highHz = value; repaint(); })
    {
        setTooltip ("Band: low cut and high cut on the slowed-down sound. Double-click: full band.");
        low.sendInitialUpdate();
        high.sendInitialUpdate();
    }

    static float toPosition (float hz) { return std::log (hz / 20.0f) / std::log (1000.0f); }
    static float fromPosition (float p) { return 20.0f * std::pow (1000.0f, juce::jlimit (0.0f, 1.0f, p)); }

    juce::Rectangle<float> track() const { return getLocalBounds().toFloat().reduced (8.0f, 0.0f).withTrimmedTop (16.0f).withHeight (16.0f); }
    float xFor (float hz) const { const auto t = track(); return t.getX() + toPosition (hz) * t.getWidth(); }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (! isEnabled())
            return;

        draggingLow = std::abs (e.position.x - xFor (lowHz)) <= std::abs (e.position.x - xFor (highHz));
        (draggingLow ? low : high).beginGesture();
        mouseDrag (e);
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (! isEnabled())
            return;

        const auto t = track();
        const auto hz = fromPosition ((e.position.x - t.getX()) / t.getWidth());

        // Chaque poignée reste dans la plage de son paramètre, et jamais au-delà de l'autre.
        if (draggingLow)
            low.setValueAsPartOfGesture (juce::jlimit (20.0f, juce::jmin (2000.0f, highHz), hz));
        else
            high.setValueAsPartOfGesture (juce::jlimit (juce::jmax (1000.0f, lowHz), 20000.0f, hz));
    }

    void mouseUp (const juce::MouseEvent&) override
    {
        if (isEnabled())
            (draggingLow ? low : high).endGesture();
    }

    void mouseDoubleClick (const juce::MouseEvent&) override
    {
        if (! isEnabled())
            return;

        low.setValueAsCompleteGesture (20.0f);
        high.setValueAsCompleteGesture (20000.0f);
    }

    void paint (juce::Graphics& g) override
    {
        const auto t = track();
        const auto lowX = xFor (lowHz), highX = xFor (highHz);

        g.setColour (Theme::textDim);
        g.setFont (Theme::font (9.0f));
        g.drawText ("BAND", getLocalBounds().toFloat().reduced (8.0f, 0.0f).removeFromTop (14.0f), juce::Justification::centredLeft, false);

        g.setFont (Theme::value (12.0f));
        g.setColour (Theme::text.withAlpha (0.85f));
        g.drawText (ParamFormat::hz (lowHz) + "  -  " + ParamFormat::hz (highHz),
                    getLocalBounds().toFloat().reduced (8.0f, 0.0f).removeFromTop (14.0f), juce::Justification::centredRight, false);

        // Rail, bande passante allumée, poignées.
        const auto rail = t.withSizeKeepingCentre (t.getWidth(), 3.0f);
        g.setColour (Theme::grid.brighter (0.4f));
        g.fillRoundedRectangle (rail, 1.5f);
        g.setColour (accent.withAlpha (0.85f));
        g.fillRect (juce::Rectangle<float> (lowX, rail.getY(), highX - lowX, rail.getHeight()));

        for (const auto x : { lowX, highX })
        {
            const auto thumb = juce::Rectangle<float> (10.0f, 16.0f).withCentre ({ x, t.getCentreY() });
            g.setColour (Theme::panel.brighter (0.3f));
            g.fillRoundedRectangle (thumb, 3.0f);
            g.setColour (accent);
            g.drawRoundedRectangle (thumb.reduced (0.5f), 3.0f, 1.2f);
        }
    }

    juce::Colour accent;
    juce::RangedAudioParameter& lowParameter;
    juce::RangedAudioParameter& highParameter;
    juce::ParameterAttachment low, high;
    float lowHz = 20.0f, highHz = 20000.0f;
    bool draggingLow = true;
};
