#pragma once

// Reverse : segments relus à l'envers (Reverse de Chrysalis). Presets = modes du module, grand bouton = Amount (0 % = sec exact).
#include "single/SingleProcessor.h"
#include "dsp/modules/Reverse.h"
#include "../_common/MixVisual.h"

inline SingleSpec makeSpec()
{
    SingleSpec spec;
    spec.name = "Reverse";
    spec.createModule = [] { return std::make_unique<Reverse>(); };
    spec.sideControls = { "division", "fade" };
    spec.createVisual = MixViz::visualFor (MixViz::reverse);
    return spec;
}
