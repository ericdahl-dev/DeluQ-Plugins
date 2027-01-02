#include "DeluqShell.h"

namespace deluq {

Shell::Shell() : AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true)) {
}

void Shell::begin(std::unique_ptr<Engine> engine) {
	engine_ = std::move(engine);
	setLatencySamples(engine_->latency());
}

void Shell::prepareToPlay(double sampleRate, int samplesPerBlock) {
	// The engine holds no lock any more: this tells the host, which may save or stop the plugin before it returns
	setLatencySamples(engine_->prepare(sampleRate, samplesPerBlock));
}

void Shell::releaseResources() {
	engine_->release();
}

bool Shell::isBusesLayoutSupported(BusesLayout const& layouts) const {
	return layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

// JUCE's own version drops the MIDI, and a key that is let go meanwhile would sound on afterwards
void Shell::processBlockBypassed(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages) {
	processBlock(buffer, midiMessages);
	buffer.clear();
}

void Shell::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages) {
	int const numSamples = buffer.getNumSamples();
	int const totalCh = buffer.getNumChannels();
	for (int ch = 2; ch < totalCh; ++ch) {
		buffer.clear(ch, 0, numSamples);
	}
	if (totalCh < 2) {
		return;
	}
	for (auto const meta : midiMessages) { // meta.getMessage() would copy, and allocate for a long SysEx
		if (meta.numBytes > 0 && meta.data[0] < 0xF0u) { // no SysEx, clock and the like
			engine_->midi(meta.samplePosition, meta.data, meta.numBytes);
		}
	}
	if (numSamples <= 0) {
		return; // its MIDI waits for the next block, behind what the engine still holds
	}
	engine_->tempo(getPlayHead());
	engine_->render(buffer.getWritePointer(0), buffer.getWritePointer(1), numSamples);
}

} // namespace deluq
