#pragma once

// Phaser : phaser à passe-tout (VintagePhaser de Chrysalis). Presets = modes du module, grand bouton = Amount (0 % = sec exact).
#include "single/SingleProcessor.h"
#include "dsp/modules/VintagePhaser.h"
#include "../_common/MixVisual.h"

inline SingleSpec makeSpec()
{
    SingleSpec spec;
    spec.name = "Phaser";
    spec.createModule = [] { return std::make_unique<VintagePhaser>(); };
    spec.sideControls = { "rate", "feedback" };
    spec.createVisual = MixViz::visualFor (MixViz::phaser);
    return spec;
}
