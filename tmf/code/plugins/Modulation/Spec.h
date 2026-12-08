#pragma once

// Modulation : tremolo, vibrato, auto-pan (Modulation de Chrysalis). Presets = modes du module, grand bouton = Amount (0 % = sec exact).
#include "single/SingleProcessor.h"
#include "dsp/modules/Modulation.h"
#include "../_common/MixVisual.h"

inline SingleSpec makeSpec()
{
    SingleSpec spec;
    spec.name = "Modulation";
    spec.createModule = [] { return std::make_unique<Modulation>(); };
    spec.sideControls = { "sync", "stereo" };
    spec.bigKnobLabel = "Depth";
    spec.createVisual = MixViz::visualFor (MixViz::modulation);
    return spec;
}
