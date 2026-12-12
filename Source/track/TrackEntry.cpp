// ChordZimmer Track's entry point, apart from TrackProcessor.cpp so the snapshot test can build
// both plug-ins into one app.
#include "TrackProcessor.h"

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new chordzimmer::TrackProcessor();
}
