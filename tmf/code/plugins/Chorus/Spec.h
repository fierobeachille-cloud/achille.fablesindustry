#pragma once

// Chorus : chorus à plusieurs voix (HyperChorus de Chrysalis). Presets = modes du module, grand bouton = Amount (0 % = sec exact).
#include "single/SingleProcessor.h"
#include "dsp/modules/HyperChorus.h"
#include "../_common/MixVisual.h"

inline SingleSpec makeSpec()
{
    SingleSpec spec;
    spec.name = "Chorus";
    spec.createModule = [] { return std::make_unique<HyperChorus>(); };
    spec.sideControls = { "rate", "width" };
    spec.createVisual = MixViz::visualFor (MixViz::chorus);
    return spec;
}
