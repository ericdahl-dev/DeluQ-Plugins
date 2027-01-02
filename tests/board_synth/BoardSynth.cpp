#include "tests/board_synth/BoardSynth.h"

juce::AudioProcessorEditor* board_synth::Processor::createEditor() {
	return new juce::GenericAudioProcessorEditor(*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() {
	return new board_synth::Processor();
}
