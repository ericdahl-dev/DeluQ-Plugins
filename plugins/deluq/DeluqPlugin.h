// What DeluQ adds to the plugin it shares its code with (../deluge_synth/SynthProcessor), in one member: there the hooks are a line or two.
#pragma once
#include "DeluqModel.h"
#include "common/block_resampler.h"
#include "dsp/stereo_sample.h"
#include <atomic>
#include <span>

namespace deluq {

/// Holds the parameters of the Deluge's sound around the synth (volume, filters, effects), which work inside but which a host doesn't see.
class Inside final : public juce::AudioProcessor {
public:
	juce::String const getName() const override { return "DeluQ's sound"; }
	void prepareToPlay(double, int) override {}
	void releaseResources() override {}
	void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override {}
	using juce::AudioProcessor::processBlock;
	double getTailLengthSeconds() const override { return 0; }
	bool acceptsMidi() const override { return false; }
	bool producesMidi() const override { return false; }
	juce::AudioProcessorEditor* createEditor() override { return nullptr; }
	bool hasEditor() const override { return false; }
	int getNumPrograms() override { return 1; }
	int getCurrentProgram() override { return 0; }
	void setCurrentProgram(int) override {}
	juce::String const getProgramName(int) override { return {}; }
	void changeProgramName(int, juce::String const&) override {}
	void getStateInformation(juce::MemoryBlock&) override {}
	void setStateInformation(void const*, int) override {}
};

/// The change from one sound to the next, on the audio thread, without a click: what sounds is faded out in 6 ms before its voices end,
/// and the notes that come meanwhile start on the next one. Only one synth ever plays. In silence the change is made at once.
class Swap {
public:
	using Midi = deluge::vst::BlockResampler::TimedMidiEvent;

	/// At the start of a block: whether the next sound has to wait.
	bool waits(bool isPending) {
		if (!isPending) {
			left_ = kNone;
		}
		else if (left_ == kNone && sounds_) {
			left_ = kLength;
		}
		return left_ != kNone;
	}
	/// Between two pieces: whether the old sound has gone.
	[[nodiscard]] bool isOver() const { return left_ == 0; }
	void end() {
		left_ = kNone;
		sounds_ = false;
	}
	/// Whether the event is kept for the next sound.
	bool keeps(Midi const& event) {
		if (left_ == kNone) {
			return false;
		}
		if (count_ < kept_.size()) {
			kept_[count_++] = event;
		}
		return true;
	}
	template <typename Handle>
	void giveKept(Handle&& handle) {
		if (left_ != kNone) {
			return;
		}
		size_t const count = count_;
		count_ = 0;
		for (size_t i = 0; i < count; i++) {
			handle(kept_[i]);
		}
	}
	/// What the sound has rendered, before the reverb.
	void hear(std::span<StereoSample> audio, std::span<int32_t> reverb) {
		if (left_ == kNone) {
			sounds_ = false;
			for (StereoSample const& sample : audio) {
				sounds_ = sounds_ || std::abs(int64_t(sample.l)) > kSilence || std::abs(int64_t(sample.r)) > kSilence;
			}
			return;
		}
		for (size_t i = 0; i < audio.size(); i++) {
			left_ -= left_ > 0 ? 1 : 0;
			int64_t const straight = int64_t(left_) * 32768 / kLength;
			int64_t const gain = straight * straight * (3 * 32768 - 2 * straight) >> 30; // it starts and ends level
			audio[i].l = int32_t(audio[i].l * gain >> 15);
			audio[i].r = int32_t(audio[i].r * gain >> 15);
			reverb[i] = int32_t(reverb[i] * gain >> 15);
		}
	}

private:
	static constexpr int kNone = -1;
	static constexpr int kLength = 264; ///< samples at 44.1 kHz
	static constexpr int64_t kSilence = 1 << 10;
	int left_ = kNone;
	bool sounds_ = false;
	std::array<Midi, 64> kept_{};
	size_t count_ = 0;
};

class Plugin {
public:
	explicit Plugin(deluge::vst::SynthProcessor& plugin);

	Inside inside;
	Asked asked;
	Knobs knobs;
	Model model;

	// The audio thread's
	Swap swap;
	bool silent = false; ///< the set's sound is for a synth this version doesn't have: no note is played

	// While a sound is loaded, under the plugin's lock
	Whose nextWhose{};
	bool nextIsSilent = false;
	void loaded(deluge::vst::ParsedPatchState& sound);
	[[nodiscard]] int loadedSynth() const { return loadedSynth_; }

	/// The knobs as they are now, into a sound that is about to be written.
	void write(deluge::vst::VstSound& sound, ParamManagerForTimeline& params) const;

private:
	int loadedSynth_ = -1;
};

} // namespace deluq
