#pragma once

// Pumper : volume qui pompe au tempo (Pumper de Chrysalis). Presets = modes du module, grand bouton = Amount (0 % = sec exact).
#include "single/SingleProcessor.h"
#include "dsp/modules/Pumper.h"
#include "../_common/MixVisual.h"

inline SingleSpec makeSpec()
{
    SingleSpec spec;
    spec.name = "Pumper";
    spec.createModule = [] { return std::make_unique<Pumper>(); };
    spec.sideControls = { "division", "release" };
    spec.bigKnobLabel = "Depth";
    spec.createVisual = MixViz::visualFor (MixViz::pumper);
    return spec;
}
