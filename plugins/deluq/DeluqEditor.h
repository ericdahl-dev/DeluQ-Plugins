// DeluQ's window, a plain one until its page with eight knobs is designed: which preset plays, the presets that come with the plugin by
// synth, and a file from elsewhere by the button or dropped on the window.
#pragma once
#include "plugins/deluge_synth/SynthProcessor.h"
#include <juce_audio_utils/juce_audio_utils.h>
#include <memory>

namespace deluq {

class DeluqEditor final : public juce::AudioProcessorEditor, public juce::FileDragAndDropTarget, private juce::Timer {
public:
	explicit DeluqEditor(deluge::vst::SynthProcessor& processor);

	void paint(juce::Graphics& g) override;
	void resized() override;
	bool isInterestedInFileDrag(juce::StringArray const& files) override;
	void filesDropped(juce::StringArray const& files, int x, int y) override;

private:
	void timerCallback() override;
	void showPresets();
	void step(int by);
	void chooseFile();
	void load(juce::File const& file);
	/// Which of the plugin's own presets plays, by its name; -1: none of them.
	int playing() const;

	deluge::vst::SynthProcessor& processor_;
	juce::TextButton preset_, previous_{"<"}, next_{">"}, open_{"Load file..."};
	juce::Label said_;
	std::unique_ptr<juce::FileChooser> chooser_;
};

} // namespace deluq
