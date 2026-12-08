#include "single/SingleProcessor.h"
#include "dsp/modules/HyperChorus.h"

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    SingleSpec spec;
    spec.name = "Single Example";
    spec.createModule = [] { return std::make_unique<HyperChorus>(); };
    spec.sideControls = { "rate", "width" };
    return new SingleProcessor (std::move (spec));
}
