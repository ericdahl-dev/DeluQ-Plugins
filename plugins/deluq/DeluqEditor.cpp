#include "DeluqEditor.h"

namespace deluq {

DeluqEditor::DeluqEditor(deluge::vst::SynthProcessor& processor)
    : AudioProcessorEditor(processor), model_(processor.deluq().model), window_(model_) {
	setLookAndFeel(&plain_);
	setWantsKeyboardFocus(false);
	setMouseClickGrabsKeyboardFocus(false);
	window_.size = [this] { return juce::roundToInt(float(getWidth()) / kWidth * 100); };
	window_.setSize = [this](int percent) { setSize(juce::roundToInt(kWidth * float(percent) / 100), juce::roundToInt(kHeight * float(percent) / 100)); };
	window_.fits = [this](int percent) { return fits(percent); };
	window_.parameter = [&processor](int knob) -> juce::AudioProcessorParameter& { return processor.deluq().knobs[knob]; };
	window_.addHostMenu = [this](juce::AudioProcessorParameter& parameter, juce::PopupMenu& menu) {
		if (auto* const host = getHostContext()) {
			if (auto const its = host->getContextMenuForParameter(&parameter)) {
				menu.addSeparator();
				auto const theirs = its->getEquivalentPopupMenu();
				for (juce::PopupMenu::MenuItemIterator item(theirs); item.next();) {
					menu.addItem(item.getItem());
				}
			}
		}
	};
	addAndMakeVisible(window_);
	limits_.setSizeLimits(int(kWidth), int(kHeight), int(2 * kWidth), int(2 * kHeight));
	limits_.setFixedAspectRatio(kWidth / kHeight);
	setConstrainer(&limits_);
	int const width = juce::jlimit(int(kWidth), int(2 * kWidth), model_.windowWidth());
	setSize(width, width / 2);
	setResizable(true, true);
}
DeluqEditor::~DeluqEditor() {
	setLookAndFeel(nullptr);
}

void DeluqEditor::resized() {
	window_.setTransform(juce::AffineTransform::scale(float(getWidth()) / kWidth));
	model_.setWindowWidth(getWidth());
}

bool DeluqEditor::fits(int percent) const {
	auto const* const display = juce::Desktop::getInstance().getDisplays().getDisplayForRect(getScreenBounds());
	return display == nullptr
	       || (float(display->userArea.getWidth()) >= kWidth * float(percent) / 100 && float(display->userArea.getHeight()) >= kHeight * float(percent) / 100);
}

} // namespace deluq
