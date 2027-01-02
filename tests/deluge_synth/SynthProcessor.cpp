#include "tests/deluge_synth/SynthProcessor.h"
#include "plugins/deluq/deluge_screens/SynthEditor.h"

juce::AudioProcessorEditor* deluge::vst::SynthProcessor::createEditor() {
	return new SynthEditor(*this, firmware());
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() {
	return new deluge::vst::SynthProcessor();
}
