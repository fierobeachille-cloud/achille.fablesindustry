#pragma once

// HalfTime : ralenti calé sur le tempo (Halftime de Chrysalis). Presets = modes du module, grand bouton = Amount (0 % = sec exact).
#include "single/SingleProcessor.h"
#include "dsp/modules/Halftime.h"
#include "../_common/MixVisual.h"

inline SingleSpec makeSpec()
{
    SingleSpec spec;
    spec.name = "HalfTime";
    spec.createModule = [] { return std::make_unique<Halftime>(); };
    spec.sideControls = { "division", "speed" };
    spec.createVisual = MixViz::visualFor (MixViz::halftime);
    return spec;
}
