#pragma once

// Composant du dessin central, commun aux 16 plugins seuls : lit le grand bouton (et au besoin un réglage du module)
// 30 fois par seconde et appelle le dessin de la maquette, mis à l'échelle de la zone (espace 380 x 214).

#include "single/SingleProcessor.h"
#include "single/Theme.h"
#include "MixVisuals.h"

namespace MixViz
{
    class Visual : public juce::Component, private juce::Timer
    {
    public:
        using Draw = std::function<void (juce::Graphics&, const State&)>;

        // valueSuffix : réglage du module lu dans State::value (vide = aucun).
        Visual (SingleProcessor& p, Draw drawFunction, const juce::String& valueSuffix = {})
            : draw (std::move (drawFunction))
        {
            auto& state = p.getState();
            amountValue = state.getRawParameterValue (p.getAmountParamId());

            if (valueSuffix.isNotEmpty())
            {
                extraValue = state.getRawParameterValue (p.paramId (valueSuffix));
                extraParam = state.getParameter (p.paramId (valueSuffix));
            }

            font = Mix::Fonts::title (20.0f);
            setInterceptsMouseClicks (false, false);
            startTimerHz (30);
        }

        void paint (juce::Graphics& g) override
        {
            State s;
            s.amount = amountValue != nullptr ? juce::jlimit (0.0f, 1.0f, amountValue->load() * 0.01f) : 0.5f;
            s.time = (juce::Time::getMillisecondCounterHiRes() - start) * 0.001;
            s.font = font;
            s.value = extraValue != nullptr ? extraValue->load() : 0.0f;

            const auto area = getLocalBounds().toFloat();
            const auto scale = juce::jmin (area.getWidth() / W, area.getHeight() / H);
            const auto x = area.getCentreX() - W * scale * 0.5f, y = area.getCentreY() - H * scale * 0.5f;

            juce::Graphics::ScopedSaveState save (g);
            g.addTransform (juce::AffineTransform::scale (scale).translated (x, y));
            draw (g, s);
        }

        // Texte du réglage lu (ex. nombre de prises du Doubler).
        juce::String extraText() const { return extraParam != nullptr ? extraParam->getCurrentValueAsText() : juce::String(); }

    private:
        void timerCallback() override { repaint(); }

        Draw draw;
        std::atomic<float>* amountValue = nullptr;
        std::atomic<float>* extraValue = nullptr;
        juce::RangedAudioParameter* extraParam = nullptr;
        juce::Font font { juce::FontOptions {} };
        const double start = juce::Time::getMillisecondCounterHiRes();
    };

    // Raccourci pour SingleSpec::createVisual.
    using DrawFunction = void (*) (juce::Graphics&, const State&);
    using VisualFactory = std::function<std::unique_ptr<juce::Component> (SingleProcessor&)>;

    inline VisualFactory visualFor (DrawFunction fn, juce::String valueSuffix = {})
    {
        return [fn, valueSuffix] (SingleProcessor& p) -> std::unique_ptr<juce::Component>
        {
            return std::make_unique<Visual> (p, fn, valueSuffix);
        };
    }
}
