#pragma once

// Splinter : séquenceur de tranches (module Scatter de Chrysalis). Presets = modes du module, grand bouton = Amount (0 % = sec exact).
#include "single/SingleProcessor.h"
#include "dsp/modules/Scatter.h"
#include "../_common/MixVisual.h"

inline SingleSpec makeSpec()
{
    SingleSpec spec;
    spec.name = "Splinter";
    spec.createModule = [] { return std::make_unique<Scatter>(); };
    spec.sideControls = { "division", "chaos_amount" };
    spec.createVisual = MixViz::visualFor (MixViz::splinter);
    return spec;
}
