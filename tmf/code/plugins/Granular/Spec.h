#pragma once

// Granular : nuage de grains (Granular de Chrysalis). Presets = modes du module, grand bouton = Amount (0 % = sec exact).
#include "single/SingleProcessor.h"
#include "dsp/modules/Granular.h"
#include "../_common/MixVisual.h"

inline SingleSpec makeSpec()
{
    SingleSpec spec;
    spec.name = "Granular";
    spec.createModule = [] { return std::make_unique<Granular>(); };
    spec.sideControls = { "size", "density" };
    spec.createVisual = MixViz::visualFor (MixViz::granular);
    return spec;
}
