#pragma once

// Flanger : flanger (Flanger de Chrysalis). Presets = modes du module, grand bouton = Amount (0 % = sec exact).
#include "single/SingleProcessor.h"
#include "dsp/modules/Flanger.h"
#include "../_common/MixVisual.h"

inline SingleSpec makeSpec()
{
    SingleSpec spec;
    spec.name = "Flanger";
    spec.createModule = [] { return std::make_unique<Flanger>(); };
    spec.sideControls = { "rate", "feedback" };
    spec.createVisual = MixViz::visualFor (MixViz::flanger);
    return spec;
}
