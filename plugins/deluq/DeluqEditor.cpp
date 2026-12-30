#include "DeluqEditor.h"
#include "DeluqPresetList.h"
#include <algorithm>

namespace deluq {

DeluqEditor::DeluqEditor(deluge::vst::SynthProcessor& processor) : AudioProcessorEditor(processor), processor_(processor) {
	preset_.setTooltip("Choose a preset");
	preset_.onClick = [this] { showPresets(); };
	previous_.onClick = [this] { step(-1); };
	next_.onClick = [this] { step(1); };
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

int DeluqEditor::playing() const {
	auto const name = processor_.getPatchName();
	auto const at = std::ranges::find(presets(), name, &Preset::name);
	return at == presets().end() ? -1 : int(at - presets().begin());
}

void DeluqEditor::timerCallback() {
	processor_.drainRetiredSnapshotsForUi();
	int const at = playing();
	juce::String const name(processor_.getPatchName());
	preset_.setButtonText(at < 0 ? name : juce::String(presets()[size_t(at)].synth) + "   " + name);
	said_.setText(processor_.getLastErrorText(), juce::dontSendNotification);
}

void DeluqEditor::showPresets() {
	juce::PopupMenu menu;
	juce::PopupMenu synth;
	auto const& all = presets();
	int const now = playing();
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
			Preset const& preset = presets()[size_t(chosen) - 1];
			(void)safe->processor_.loadDelugeXmlPreset(preset.xml, preset.name);
		}
	});
}

void DeluqEditor::step(int by) {
	int const count = int(presets().size());
	int const at = playing();
	int const to = at < 0 ? 0 : (at + by + count) % count;
	(void)processor_.loadDelugeXmlPreset(presets()[size_t(to)].xml, presets()[size_t(to)].name);
}

void DeluqEditor::load(juce::File const& file) {
	(void)processor_.loadDelugeXmlPreset(file.loadFileAsString().toStdString(), file.getFileNameWithoutExtension().toStdString());
}

void DeluqEditor::chooseFile() {
	chooser_ = std::make_unique<juce::FileChooser>("Load a DeluQ preset", juce::File(), "*.xml;*.XML");
	juce::Component::SafePointer<DeluqEditor> safe(this);
	chooser_->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
	                      [safe](juce::FileChooser const& chooser) {
		                      if (safe != nullptr && chooser.getResult().existsAsFile()) {
			                      safe->load(chooser.getResult());
		                      }
	                      });
}

bool DeluqEditor::isInterestedInFileDrag(juce::StringArray const& files) {
	return files.size() == 1 && files[0].endsWithIgnoreCase(".xml");
}

void DeluqEditor::filesDropped(juce::StringArray const& files, int /*x*/, int /*y*/) {
	load(juce::File(files[0]));
}

} // namespace deluq
