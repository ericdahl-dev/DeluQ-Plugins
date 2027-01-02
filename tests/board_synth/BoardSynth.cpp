#include "tests/board_synth/BoardSynth.h"
#include "plugins/deluq/deluge_screens/SoundPage.h"

namespace board_synth {

// A saw through the band filter
char const* const Processor::kFirst = R"(<?xml version="1.0" encoding="UTF-8"?>
<sound firmwareVersion="c1.4.0" earliestCompatibleFirmware="4.1.0-alpha" polyphonic="poly" voicePriority="1" mode="subtractive"
	lpfMode="SVF_Band" modFXType="none">
	<osc1 type="saw" transpose="0" cents="0" retrigPhase="0" />
	<osc2 type="square" transpose="0" cents="0" retrigPhase="0" />
	<unison num="1" detune="8" />
	<defaultParams portamento="0x80000000" oscAVolume="0x7FFFFFFF" oscBVolume="0x80000000" noiseVolume="0x80000000" volume="0x4CCCCCA8"
		pan="0x00000000" lpfFrequency="0x08000000" lpfResonance="0x10000000" hpfFrequency="0x80000000" hpfResonance="0x80000000">
		<envelope1 attack="0xD0000000" decay="0xF0000000" sustain="0x10000000" release="0xE0000000" />
	</defaultParams>
</sound>
)";

Processor::Processor() {
	begin(deluq::makeEngine(none_));
	engine().takeDelugeSounds();
	if (wrapperType == wrapperType_Standalone) {
		load(kFirst);
	}
	keys.addListener(this);
}
Processor::~Processor() {
	keys.removeListener(this);
	end();
}

void Processor::setStateInformation(void const* data, int size) {
	std::string text;
	deluq::Assets assets;
	if (engine().open(data, size, text, assets)) {
		load(text);
	}
}

void Processor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) {
	for (size_t note = 0; note < down_.size(); note++) {
		if (bool const down = down_[note].load(std::memory_order_relaxed); down != sent_[note]) {
			sent_[note] = down;
			uint8_t const bytes[3] = {uint8_t(down ? 0x90 : 0x80), uint8_t(note), 100};
			engine().midi(0, bytes, 3);
		}
	}
	Shell::processBlock(buffer, midi);
	loudest.store(std::max(loudest.load(std::memory_order_relaxed), buffer.getMagnitude(0, buffer.getNumSamples())), std::memory_order_relaxed);
}

namespace {
class Window final : public juce::AudioProcessorEditor, private juce::Timer {
public:
	explicit Window(Processor& processor) : AudioProcessorEditor(processor), processor_(processor), page_(processor.engine()) {
		addAndMakeVisible(page_);
		addAndMakeVisible(keys_);
		for (auto* const button : {&open_, &save_}) {
			addAndMakeVisible(button);
		}
		open_.onClick = [this] { choose(false); };
		save_.onClick = [this] { choose(true); };
		keys_.setAvailableRange(36, 96);
		keys_.setKeyWidth(float(page_.getWidth()) / 36); // its white keys
		setSize(page_.getWidth(), page_.getHeight() + 70);
		// For CI, where nobody plays: the app holds a note, writes what came of it and ends
		report_ = juce::SystemStats::getEnvironmentVariable("DELUGE_SYNTH_REPORT", {});
		if (report_.isNotEmpty()) {
			startTimer(1500);
		}
	}

	void paint(juce::Graphics& g) override { g.fillAll(juce::Colours::black); }
	void resized() override {
		auto place = getLocalBounds();
		keys_.setBounds(place.removeFromBottom(70));
		page_.setBounds(place);
		save_.setBounds(getWidth() - 72, 6, 60, 22);
		open_.setBounds(getWidth() - 138, 6, 60, 22);
	}

private:
	void choose(bool save) {
		files_ = std::make_unique<juce::FileChooser>(save ? "Save the preset" : "Open a preset", juce::File(), "*.XML");
		using Browser = juce::FileBrowserComponent;
		files_->launchAsync(Browser::canSelectFiles | (save ? Browser::saveMode | Browser::warnAboutOverwriting : int(Browser::openMode)),
		                    [this, save](juce::FileChooser const& chosen) {
			                    auto const file = chosen.getResult();
			                    if (file == juce::File()) {
				                    return;
			                    }
			                    bool const right = save ? file.replaceWithText(processor_.engine().preset(), false, false, "\n")
			                                            : processor_.load(file.loadFileAsString().toStdString()) == deluq::Read::Ok;
			                    if (!right) {
				                    juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon, save ? "Not saved" : "Not opened",
				                                                           save ? file.getFullPathName() : juce::String(processor_.engine().lastError()));
			                    }
		                    });
	}
	void timerCallback() override {
		if (++ticks_ == 1) {
			processor_.keys.noteOn(1, 48, 1);
			return;
		}
		stopTimer();
		juce::File(report_).replaceWithText("sample rate " + juce::String(processor_.getSampleRate()) + ", loudest " + juce::String(processor_.loudest.load(), 4)
		                                    + "\n");
		juce::JUCEApplicationBase::quit();
	}

	Processor& processor_;
	deluge::vst::SoundPage page_;
	juce::MidiKeyboardComponent keys_{processor_.keys, juce::MidiKeyboardComponent::horizontalKeyboard};
	juce::TextButton open_{"Open"}, save_{"Save"};
	std::unique_ptr<juce::FileChooser> files_;
	juce::String report_;
	int ticks_ = 0;
};
} // namespace

juce::AudioProcessorEditor* Processor::createEditor() {
	return new Window(*this);
}

} // namespace board_synth

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() {
	return new board_synth::Processor();
}
