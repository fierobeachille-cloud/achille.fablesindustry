#pragma once

// Bitcrusher : dégradation numérique (Bitcrusher de Chrysalis). Presets = modes du module, grand bouton = Amount (0 % = sec exact).
#include "single/SingleProcessor.h"
#include "dsp/modules/Bitcrusher.h"
#include "../_common/MixVisual.h"

inline SingleSpec makeSpec()
{
    SingleSpec spec;
    spec.name = "Bitcrusher";
    spec.createModule = [] { return std::make_unique<Bitcrusher>(); };
    spec.sideControls = { "bits", "rate" };
    spec.bigKnobLabel = "Crush";
    spec.createVisual = MixViz::visualFor (MixViz::bitcrusher);
    return spec;
}
