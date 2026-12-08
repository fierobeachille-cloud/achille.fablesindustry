#include "Spec.h"

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new SingleProcessor (makeSpec());
}
