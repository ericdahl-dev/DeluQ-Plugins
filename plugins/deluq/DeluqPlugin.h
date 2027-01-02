// DeluQ, the plugin: the shell with the eight knobs, the sounds and the window.
#pragma once
#include "DeluqModel.h"
#include "DeluqShell.h"

namespace deluq {

class Plugin final : public Shell {
public:
	Plugin();
	~Plugin() override;

	juce::String const getName() const override { return "DeluQ"; }
	juce::AudioProcessorEditor* createEditor() override;
	void getStateInformation(juce::MemoryBlock& state) override;
	void setStateInformation(void const* data, int size) override;

	Asked asked;
	Knobs knobs;
	Model model;

	// For the model, which holds its lock meanwhile
	Read play(std::string_view xml, Assets const& assets, std::string_view name, Whose const& whose, bool silent = false);
	[[nodiscard]] int loadedSynth() const { return loadedSynth_; } ///< play()'s last

private:
	int loadedSynth_ = -1;
};

} // namespace deluq
