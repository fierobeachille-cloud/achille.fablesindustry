#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include "Theme.h"

// Knob « LED » dessiné en code (aucune ressource externe) : disque sombre, anneau de valeur en dégradé
// (couleur du module -> violet -> rose), couronne de points LED qui s'allument avec la valeur, repère fin.
// La valeur s'affiche (police Value) seulement au survol ou pendant le réglage.
// Un slider marqué « bipolar » (propriété) part du milieu (gains, feedback ±).
class RingKnobLookAndFeel : public juce::LookAndFeel_V4
{
public:
    static inline const juce::Identifier bipolarProperty { "bipolar" };

    explicit RingKnobLookAndFeel (juce::Colour accentColour = Theme::cyan) : accent (accentColour) {}

    void drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height, float sliderPos,
                           float startAngle, float endAngle, juce::Slider& slider) override
    {
        const auto bounds = juce::Rectangle<int> (x, y, width, height).toFloat().reduced (2.0f);
        const auto radius = juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
        const auto centre = bounds.getCentre();
        const auto ringWidth = juce::jmax (2.0f, radius * 0.09f);
        const auto arcRadius = radius - ringWidth * 2.2f;
        const auto valueAngle = startAngle + sliderPos * (endAngle - startAngle);
        const juce::PathStrokeType stroke (ringWidth, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);

        const bool bipolar = slider.getProperties()[bipolarProperty];
        const auto originPos = bipolar ? 0.5f : 0.0f;
        const auto originAngle = startAngle + originPos * (endAngle - startAngle);
        const auto lowPos = juce::jmin (originPos, sliderPos), highPos = juce::jmax (originPos, sliderPos);

        auto arc = [&] (float from, float to)
        {
            juce::Path p;
            p.addCentredArc (centre.x, centre.y, arcRadius, arcRadius, 0.0f, from, to, true);
            return p;
        };

        auto ringColour = [&] (float pos)
        {
            // Dégradé le long de la course : couleur du module, puis violet, puis rose.
            return pos < 0.5f ? accent.interpolatedWith (Theme::violet, pos * 2.0f)
                              : Theme::violet.interpolatedWith (Theme::pink, (pos - 0.5f) * 2.0f);
        };

        // Couronne de points LED.
        constexpr int numDots = 21;
        const auto dotRadius = radius - ringWidth * 0.6f;
        const auto dotSize = juce::jmax (1.6f, radius * 0.06f);

        for (int i = 0; i < numDots; ++i)
        {
            const auto pos = (float) i / (float) (numDots - 1);
            const auto angle = startAngle + pos * (endAngle - startAngle);
            const auto lit = pos >= lowPos - 0.001f && pos <= highPos + 0.001f && highPos - lowPos > 0.001f;
            const auto p = centre.getPointOnCircumference (dotRadius, angle);
            g.setColour (lit ? ringColour (pos) : Theme::grid.brighter (0.4f));
            g.fillEllipse (juce::Rectangle<float> (dotSize, dotSize).withCentre (p));
        }

        // Piste et arc de valeur en dégradé.
        g.setColour (Theme::grid);
        g.strokePath (arc (startAngle, endAngle), stroke);

        if (highPos - lowPos > 0.001f)
        {
            const auto from = startAngle + lowPos * (endAngle - startAngle);
            const auto to = startAngle + highPos * (endAngle - startAngle);
            constexpr int segments = 12;

            for (int s = 0; s < segments; ++s)
            {
                const auto a0 = from + (to - from) * (float) s / (float) segments;
                const auto a1 = from + (to - from) * (float) (s + 1) / (float) segments;
                const auto pos = lowPos + (highPos - lowPos) * ((float) s + 0.5f) / (float) segments;
                g.setColour (ringColour (pos).withAlpha (0.25f));
                g.strokePath (arc (a0, a1), juce::PathStrokeType (ringWidth * 2.6f, juce::PathStrokeType::curved, juce::PathStrokeType::butt));
                g.setColour (ringColour (pos));
                g.strokePath (arc (a0, a1), juce::PathStrokeType (ringWidth, juce::PathStrokeType::curved, juce::PathStrokeType::butt));
            }
        }

        if (bipolar)
        {
            g.setColour (Theme::textDim.withAlpha (0.7f));
            g.drawLine ({ centre.getPointOnCircumference (arcRadius + ringWidth * 1.4f, originAngle),
                          centre.getPointOnCircumference (arcRadius - ringWidth * 1.4f, originAngle) }, 1.0f);
        }

        // Disque intérieur et repère fin.
        const auto innerRadius = arcRadius - ringWidth * 1.6f;
        const auto inner = juce::Rectangle<float> (innerRadius * 2.0f, innerRadius * 2.0f).withCentre (centre);
        g.setGradientFill (juce::ColourGradient (Theme::panel.brighter (0.3f), centre.translated (0.0f, -innerRadius),
                                                 Theme::background, centre.translated (0.0f, innerRadius), false));
        g.fillEllipse (inner);
        g.setColour (Theme::grid.brighter (0.25f));
        g.drawEllipse (inner, 1.0f);

        g.setColour (Theme::text);
        g.drawLine ({ centre.getPointOnCircumference (innerRadius * 0.35f, valueAngle),
                      centre.getPointOnCircumference (innerRadius * 0.92f, valueAngle) }, 1.6f);

        // Valeur : seulement au survol ou pendant le réglage, en police Value.
        if (slider.isMouseOverOrDragging())
        {
            const auto text = slider.getTextFromValue (slider.getValue());
            g.setFont (Theme::value (juce::jmax (14.0f, innerRadius * 0.55f)));
            const auto textArea = inner.expanded (12.0f, 0.0f).withSizeKeepingCentre (inner.getWidth() + 24.0f, 18.0f);
            g.setColour (Theme::background.withAlpha (0.85f));
            g.fillRoundedRectangle (textArea, 4.0f);
            Theme::drawDigitalText (g, text, textArea, juce::Justification::centred, Theme::text);
        }
    }

private:
    juce::Colour accent;
};
