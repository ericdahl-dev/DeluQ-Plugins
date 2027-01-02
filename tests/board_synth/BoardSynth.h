// For tests only, and never shipped: DeluQ's shell with the board's engine, for a plain sound of the Deluge's own, which DeluQ itself
// doesn't play yet.
#pragma once
#include "plugins/deluq/DeluqShell.h"

namespace board_synth {

class Processor final : public deluq::Shell {
public:
	Processor() {
		begin(deluq::makeEngine(none_));
		engine().takeDelugeSounds();
	}
	~Processor() override { end(); }

	juce::String const getName() const override { return "DelugeSynthBoardForTests"; }
	juce::AudioProcessorEditor* createEditor() override;
	void getStateInformation(juce::MemoryBlock& state) override { engine().save(state, {}); }
	void setStateInformation(void const* data, int size) override {
		std::string text;
		deluq::Assets assets;
		if (engine().open(data, size, text, assets)) {
			(void)load(text);
		}
	}
	deluq::Read load(std::string_view text) {
		return engine().load(text, {}, {}, false, [](deluq::Loaded const&) {});
	}

private:
	/// DeluQ's eight knobs do nothing here
	struct : deluq::Controls {
		Control control(int) const override { return {}; }
		deluq::Positions positions() const override { return {}; }
		bool changed() const override { return false; }
		bool turned() const override { return false; }
	} none_;
};

} // namespace board_synth
