#pragma once

// Mutation : motif qui évolue de mesure en mesure (Mutation de Chrysalis). Presets = modes du module, grand bouton = Amount (0 % = sec exact).
#include "single/SingleProcessor.h"
#include "dsp/modules/Mutation.h"
#include "../_common/MixVisual.h"

inline SingleSpec makeSpec()
{
    SingleSpec spec;
    spec.name = "Mutation";
    spec.createModule = [] { return std::make_unique<Mutation>(); };
    spec.sideControls = { "evolve", "division" };
    spec.createVisual = MixViz::visualFor (MixViz::mutation);
    return spec;
}
