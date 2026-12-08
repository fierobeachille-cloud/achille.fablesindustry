#pragma once

// Stereo Width : largeur stéréo (StereoWidth de Chrysalis). Presets = modes du module, grand bouton = Amount (0 % = sec exact).
#include "single/SingleProcessor.h"
#include "WidthModule.h"
#include "../_common/MixVisual.h"

inline SingleSpec makeSpec()
{
    SingleSpec spec;
    spec.name = "Stereo Width";
    spec.createModule = [] { return std::make_unique<WidthModule>(); };
    spec.sideControls = { "bassmono", "highwidth" };
    spec.bigKnobLabel = "Width";
    spec.createVisual = MixViz::visualFor (MixViz::width);
    return spec;
}
