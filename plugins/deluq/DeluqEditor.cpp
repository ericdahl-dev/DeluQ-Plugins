#include "DeluqEditor.h"
#include "DeluqPresetList.h"
#include <algorithm>

namespace deluq {

DeluqEditor::DeluqEditor(deluge::vst::SynthProcessor& processor) : AudioProcessorEditor(processor), processor_(processor), model_(processor.deluq().model) {
	preset_.setTooltip("Choose a preset");
	preset_.onClick = [this] { showPresets(); };
	previous_.onClick = [this] { model_.step(-1); };
	next_.onClick = [this] { model_.step(1); };
	open_.onClick = [this] { chooseFile(); };
	said_.setJustificationType(juce::Justification::centred);
	said_.setColour(juce::Label::textColourId, juce::Colours::orange);
	for (juce::Component* const child : std::initializer_list<juce::Component*>{&preset_, &previous_, &next_, &open_, &said_}) {
		addAndMakeVisible(child);
	}
	setSize(480, 220);
	timerCallback();
	startTimerHz(10);
}

void DeluqEditor::paint(juce::Graphics& g) {
	g.fillAll(juce::Colour(0xff15181c));
	g.setColour(juce::Colours::white);
	g.setFont(juce::FontOptions(30.0f, juce::Font::bold));
	g.drawText("DeluQ", 0, 14, getWidth(), 36, juce::Justification::centred);
	g.setColour(juce::Colour(0xff9aa0a6));
	g.setFont(juce::FontOptions(13.0f));
	g.drawText("Test version. Drop a DeluQ preset here to play it.", 0, 50, getWidth(), 20, juce::Justification::centred);
}

void DeluqEditor::resized() {
	auto area = getLocalBounds().reduced(20).withTrimmedTop(64);
	auto row = area.removeFromTop(36);
	previous_.setBounds(row.removeFromLeft(40));
	next_.setBounds(row.removeFromRight(40));
	preset_.setBounds(row.reduced(8, 0));
	area.removeFromTop(10);
	open_.setBounds(area.removeFromTop(28).withSizeKeepingCentre(120, 28));
	said_.setBounds(area);
}

void DeluqEditor::timerCallback() {
	processor_.drainRetiredSnapshotsForUi();
	juce::String const name(model_.name());
	int const synth = model_.synth();
	preset_.setButtonText(synth < 0 ? name : juce::String(synthName(synth)) + "   " + name);
	auto const words = wordsOf(model_.event());
	said_.setText(juce::String::fromUTF8(words.c_str()), juce::dontSendNotification);
}

void DeluqEditor::showPresets() {
	juce::PopupMenu menu;
	juce::PopupMenu synth;
	auto const& all = presets();
	int const now = model_.preset();
	for (size_t i = 0; i < all.size(); i++) {
		synth.addItem(int(i) + 1, all[i].name, true, int(i) == now);
		if (i + 1 == all.size() || all[i + 1].synth != all[i].synth) {
			menu.addSubMenu(all[i].synth, synth, true, nullptr, now >= 0 && all[size_t(now)].synth == all[i].synth);
			synth = {};
		}
	}
	juce::Component::SafePointer<DeluqEditor> safe(this);
	menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(preset_), [safe](int chosen) {
		if (safe != nullptr && chosen > 0) {
			safe->model_.choosePreset(chosen - 1);
		}
	});
}

void DeluqEditor::chooseFile() {
	chooser_ = std::make_unique<juce::FileChooser>("Load a DeluQ preset", juce::File(), "*.xml;*.XML");
	juce::Component::SafePointer<DeluqEditor> safe(this);
	chooser_->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
	                      [safe](juce::FileChooser const& chooser) {
		                      if (safe != nullptr && chooser.getResult().existsAsFile()) {
			                      (void)safe->model_.loadFile(chooser.getResult());
		                      }
	                      });
}

bool DeluqEditor::isInterestedInFileDrag(juce::StringArray const& files) {
	return files.size() == 1 && files[0].endsWithIgnoreCase(".xml");
}

void DeluqEditor::filesDropped(juce::StringArray const& files, int /*x*/, int /*y*/) {
	(void)model_.dropFiles(files);
}

} // namespace deluq
