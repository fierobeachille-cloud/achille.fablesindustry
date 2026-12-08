// Tests de Modulation : socle commun (sec exact, identique à Chrysalis, presets, état, fenêtre).
#include "Spec.h"
#include "../../_common/CommonTests.h"

MIX_COMMON_TESTS ("Modulation", makeSpec, { "Tremolo", "Pulse", "Vibrato", "Wobble", "Auto Pan", "Drift" })
