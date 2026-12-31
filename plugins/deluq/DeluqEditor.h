// DeluQ's editor: the window (DeluqWindow) at any size from 720 x 360 to twice that, and what only a plugin's editor can do.
#pragma once
#include "DeluqWindow.h"
#include "plugins/deluge_synth/SynthProcessor.h"

namespace deluq {

class DeluqEditor final : public juce::AudioProcessorEditor, public juce::FileDragAndDropTarget {
public:
	explicit DeluqEditor(deluge::vst::SynthProcessor& processor);
	~DeluqEditor() override;

	Window& window() { return window_; }

	void resized() override;
	void paint(juce::Graphics&) override {}
	bool isInterestedInFileDrag(juce::StringArray const& files) override { return window_.isInterestedInFileDrag(files); }
	void fileDragEnter(juce::StringArray const& files, int x, int y) override { window_.fileDragEnter(files, x, y); }
	void fileDragExit(juce::StringArray const& files) override { window_.fileDragExit(files); }
	void filesDropped(juce::StringArray const& files, int x, int y) override { window_.filesDropped(files, x, y); }

private:
	/// The corner that sizes the window has no lines of its own: they would lie over the word beside it.
	struct Plain final : juce::LookAndFeel_V4 {
		void drawCornerResizer(juce::Graphics&, int, int, bool, bool) override {}
	};
	[[nodiscard]] bool fits(int percent) const;

	Plain plain_;
	juce::ComponentBoundsConstrainer limits_;
	Model& model_;
	Window window_;
};

} // namespace deluq
