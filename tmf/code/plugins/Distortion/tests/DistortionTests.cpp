// Tests de Distortion : socle commun (sec exact, identique à Chrysalis, presets, état, fenêtre).
#include "Spec.h"
#include "../../_common/CommonTests.h"

MIX_COMMON_TESTS ("Distortion", makeSpec, { "Soft", "Warm", "Tube", "Hard", "Crystal", "Extreme" })
