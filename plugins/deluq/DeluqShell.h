// What talks to the host: one stereo output, notes in, blocks out, the latency and the tail. The sound is the engine's (DeluqEngine.h).
// DeluQ's own part is on top of it (DeluqPlugin.h); the tests put the Deluge's own synths on top of it too (tests/deluge_synth).
#pragma once
#include "DeluqEngine.h"
#include <juce_audio_processors/juce_audio_processors.h>

namespace deluq {

class Shell : public juce::AudioProcessor {
public:
	void prepareToPlay(double sampleRate, int samplesPerBlock) override;
	void releaseResources() override;
	bool isBusesLayoutSupported(BusesLayout const& layouts) const override;
	void processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages) override;
	using juce::AudioProcessor::processBlock;
	void processBlockBypassed(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages) override;
	using juce::AudioProcessor::processBlockBypassed;

	bool hasEditor() const override { return true; }
	bool acceptsMidi() const override { return true; }
	bool producesMidi() const override { return false; }
	bool isMidiEffect() const override { return false; }
	double getTailLengthSeconds() const override { return engine_->tailSeconds(); }

	int getNumPrograms() override { return 1; }
	int getCurrentProgram() override { return 0; }
	void setCurrentProgram(int) override {}
	juce::String const getProgramName(int) override { return "Default"; }
	void changeProgramName(int, juce::String const&) override {}

	[[nodiscard]] Engine& engine() { return *engine_; }
	[[nodiscard]] Engine const& engine() const { return *engine_; }

protected:
	Shell();
	/// The first thing a constructor does once what the engine needs of it is there.
	void begin(std::unique_ptr<Engine> engine);
	/// The last, before what the engine was given goes.
	void end() { engine_.reset(); }

private:
	std::unique_ptr<Engine> engine_;
};

} // namespace deluq
