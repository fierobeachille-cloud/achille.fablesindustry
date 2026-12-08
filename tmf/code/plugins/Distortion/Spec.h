#pragma once

// Distortion : distorsion (Distortion de Chrysalis). Presets = modes du module, grand bouton = Amount (0 % = sec exact).
#include "single/SingleProcessor.h"
#include "dsp/modules/Distortion.h"
#include "../_common/MixVisual.h"

inline SingleSpec makeSpec()
{
    SingleSpec spec;
    spec.name = "Distortion";
    spec.createModule = [] { return std::make_unique<Distortion>(); };
    spec.sideControls = { "tone", "mix" };
    spec.bigKnobLabel = "Drive";
    spec.createVisual = MixViz::visualFor (MixViz::distortion);
    return spec;
}
