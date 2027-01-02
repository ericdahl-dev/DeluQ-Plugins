// For tests only, and never shipped: DeluQ's shell with the board's engine, for a plain sound of the Deluge's own, which DeluQ itself
// doesn't play yet. Its window is the page for such a sound, with keys to play it and a way to open and save a preset.
#pragma once
#include "plugins/deluq/DeluqShell.h"
#include <array>
#include <atomic>
#include <juce_audio_utils/juce_audio_utils.h>

namespace board_synth {

class Processor final : public deluq::Shell, private juce::MidiKeyboardState::Listener {
public:
	/// What the app begins with. The plugin begins with nothing, so that a preset that was refused is silent and can't pass for another.
	static char const* const kFirst;

	Processor();
	~Processor() override;

	juce::String const getName() const override { return "DelugeSynthBoardForTests"; }
	juce::AudioProcessorEditor* createEditor() override;
	void processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) override;
	using juce::AudioProcessor::processBlock;
	void getStateInformation(juce::MemoryBlock& state) override { engine().save(state, {}); }
	void setStateInformation(void const* data, int size) override;
	deluq::Read load(std::string_view text) {
		return engine().load(text, {}, {}, false, [](deluq::Loaded const&) {});
	}

	juce::MidiKeyboardState keys; ///< the window's, for the message thread alone
	std::atomic<float> loudest = 0;

private:
	void handleNoteOn(juce::MidiKeyboardState*, int, int note, float) override { down_[size_t(note)] = true; }
	void handleNoteOff(juce::MidiKeyboardState*, int, int note, float) override { down_[size_t(note)] = false; }

	std::array<std::atomic<bool>, 128> down_{};
	std::array<bool, 128> sent_{}; ///< the audio thread's

	/// DeluQ's eight knobs do nothing here
	struct : deluq::Controls {
		Control control(int) const override { return {}; }
		deluq::Positions positions() const override { return {}; }
		bool changed() const override { return false; }
		bool turned() const override { return false; }
	} none_;
};

} // namespace board_synth
