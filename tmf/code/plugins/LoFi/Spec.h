#pragma once

// Lo-Fi : usure vinyle, cassette, radio (LoFi de Chrysalis). Presets = modes du module, grand bouton = Amount (0 % = sec exact).
#include "single/SingleProcessor.h"
#include "dsp/modules/LoFi.h"
#include "ReelVisual.h"

inline SingleSpec makeSpec()
{
    SingleSpec spec;
    spec.name = "Lo-Fi";
    spec.createModule = [] { return std::make_unique<LoFi>(); };
    spec.sideControls = { "wow", "noise" };
    spec.bigKnobLabel = "Wear";
    spec.createVisual = [] (SingleProcessor& p) -> std::unique_ptr<juce::Component> { return std::make_unique<ReelVisual> (p); };
    return spec;
}
