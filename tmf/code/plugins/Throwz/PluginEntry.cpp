#include "ThrowzProcessor.h"

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new ThrowzProcessor();
}
