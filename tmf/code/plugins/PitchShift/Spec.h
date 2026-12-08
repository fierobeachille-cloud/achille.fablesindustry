#pragma once

// Pitch Shift : transposition (PitchShift de Chrysalis). Presets = modes du module, grand bouton = Amount (0 % = sec exact).
#include "single/SingleProcessor.h"
#include "PitchModule.h"
#include "../_common/MixVisual.h"

inline SingleSpec makeSpec()
{
    SingleSpec spec;
    spec.name = "Pitch Shift";
    spec.createModule = [] { return std::make_unique<PitchModule>(); };
    spec.sideControls = { "fine", "window" };
    spec.createVisual = MixViz::visualFor (MixViz::pitch, "semitones");
    return spec;
}
