// DeluQ Space, the plugin: the song's reverb or HAZE on a return track, wholly wet.
#pragma once
#include "SpaceParameters.h"
#include "SpaceSound.h"
#include "common/block_resampler.h"
#include <juce_audio_processors/juce_audio_processors.h>
#include <memory>

namespace deluq::space {

class SpaceProcessor final : public juce::AudioProcessor {
public:
	SpaceProcessor();

	juce::String const getName() const override { return "DeluQ Space"; }
	void prepareToPlay(double sampleRate, int samplesPerBlock) override;
	void releaseResources() override {}
	void reset() override;
	bool isBusesLayoutSupported(BusesLayout const& layouts) const override;
	void processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) override;
	/// Silent, not what comes in: on a return track that would add every track that sends to the mix once more.
	void processBlockBypassed(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) override;
	using juce::AudioProcessor::processBlock;
	using juce::AudioProcessor::processBlockBypassed;
	double getTailLengthSeconds() const override;
	bool acceptsMidi() const override { return false; }
	bool producesMidi() const override { return false; }
	bool hasEditor() const override { return true; }
	juce::AudioProcessorEditor* createEditor() override;
	int getNumPrograms() override { return 1; }
	int getCurrentProgram() override { return 0; }
	void setCurrentProgram(int) override {}
	juce::String const getProgramName(int) override { return {}; }
	void changeProgramName(int, juce::String const&) override {}
	void getStateInformation(juce::MemoryBlock& state) override;
	void setStateInformation(void const* data, int size) override;

private:
	Parameters parameters_;
	std::unique_ptr<Sound> sound_ = std::make_unique<Sound>();
	deluge::vst::BlockResampler resampler_;
	double tempo_ = 120; ///< The host's last. The audio thread's
};

} // namespace deluq::space
