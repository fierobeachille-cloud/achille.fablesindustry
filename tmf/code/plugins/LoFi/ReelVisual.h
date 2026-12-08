#pragma once

// Dessin du Lo-Fi : la bobine du X de The Mix, qui tourne de plus en plus de travers quand on pousse Wear.
// Image gardée en membre (pas de cache statique : pluginval peut décharger le plugin pendant que le cache vit encore).
#include "../_common/MixVisual.h"
#include "ReelImageData.h"

class ReelVisual : public juce::Component, private juce::Timer
{
public:
    explicit ReelVisual (SingleProcessor& p)
        : reel (juce::ImageFileFormat::loadFrom (ReelImageData::png, sizeof (ReelImageData::png)))
    {
        amountValue = p.getState().getRawParameterValue (p.getAmountParamId());
        setInterceptsMouseClicks (false, false);
        startTimerHz (30);
    }

    void paint (juce::Graphics& g) override
    {
        MixViz::State s;
        s.amount = amountValue != nullptr ? juce::jlimit (0.0f, 1.0f, amountValue->load() * 0.01f) : 0.5f;
        s.time = (juce::Time::getMillisecondCounterHiRes() - start) * 0.001;

        const auto area = getLocalBounds().toFloat();
        const auto scale = juce::jmin (area.getWidth() / MixViz::W, area.getHeight() / MixViz::H);
        juce::Graphics::ScopedSaveState save (g);
        g.addTransform (juce::AffineTransform::scale (scale).translated (area.getCentreX() - MixViz::W * scale * 0.5f,
                                                                          area.getCentreY() - MixViz::H * scale * 0.5f));
        MixViz::lofi (g, s, reel, phase);
    }

private:
    void timerCallback() override
    {
        // Vitesse de bande : régulière à Wear 0, puis pleurage (lent) et scintillement (rapide) de plus en plus forts.
        const auto amount = amountValue != nullptr ? juce::jlimit (0.0f, 1.0f, amountValue->load() * 0.01f) : 0.5f;
        const auto t = (juce::Time::getMillisecondCounterHiRes() - start) * 0.001;
        const auto speed = 1.6f * (1.0f + amount * (0.45f * (float) std::sin (t * 1.3) + 0.15f * (float) std::sin (t * 11.0)));
        phase += speed / 30.0f;
        repaint();
    }

    const juce::Image reel;
    std::atomic<float>* amountValue = nullptr;
    float phase = 0.0f;
    const double start = juce::Time::getMillisecondCounterHiRes();
};
