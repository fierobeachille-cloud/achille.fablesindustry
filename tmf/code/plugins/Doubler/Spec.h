#pragma once

// Doubler : doublage de prise (Doubler de Chrysalis). Presets = modes du module, grand bouton = Amount (0 % = sec exact).
#include "single/SingleProcessor.h"
#include "dsp/modules/Doubler.h"
#include "../_common/MixVisual.h"

inline SingleSpec makeSpec()
{
    SingleSpec spec;
    spec.name = "Doubler";
    spec.createModule = [] { return std::make_unique<Doubler>(); };
    spec.sideControls = { "voices", "width" };
    spec.createVisual = MixViz::visualFor (MixViz::doubler, "voices");
    return spec;
}
