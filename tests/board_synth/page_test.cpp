// The page for a plain sound of the Deluge's own, without a host: it shows what the preset holds, each control moves its setting and no
// other, and a load moves the controls.
//   board_page_test <folder for the pictures and the WAV>      exit 1 if something is wrong
#include "plugins/deluq/deluge_screens/SoundPage.h"
#include "tests/board_synth/BoardSynth.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace {
using Page = deluge::vst::SoundPage;
using Values = std::array<int32_t, Page::kParts>;
int wrong = 0;
void check(bool right, std::string const& what) {
	std::printf("%s %s\n", right ? "ok   " : "WRONG", what.c_str());
	wrong += right ? 0 : 1;
}
constexpr char const* kNames[Page::kParts] = {"mode", "frequency", "resonance", "attack", "decay", "sustain", "release", "volume"};

Values valuesOf(deluq::Engine const& engine) {
	Values all;
	for (int i = 0; i < Page::kParts; i++) {
		all[size_t(i)] = engine.setting(i);
	}
	return all;
}
/// Every control against the engine
bool shows(Page& page, deluq::Engine const& engine) {
	bool right = page.mode().getText() == juce::String(engine.settingText(Page::kMode, engine.setting(Page::kMode)));
	auto const near = [](double one, double other) { return std::abs(one - other) < 2e-4; };
	auto const place = [&](int part) { return (double(engine.setting(part)) + 2147483648.0) / 4294967295.0; };
	for (int i = Page::kFrequency; i < Page::kParts; i++) {
		auto& slider = page.knob(Page::Part(i)).slider();
		right = right && near(slider.getValue(), place(i)) && slider.getTextFromValue(slider.getValue()) == juce::String(engine.settingText(i, engine.setting(i)));
	}
	auto const& envelope = page.envelope().getParams();
	return right && near(envelope.attack01, place(Page::kAttack)) && near(envelope.decay01, place(Page::kDecay))
	       && near(envelope.sustain01, place(Page::kSustain)) && near(envelope.release01, place(Page::kRelease))
	       && near(page.curve().getParams().lpfFreq01, place(Page::kFrequency)) && near(page.curve().getParams().lpfRes01, place(Page::kResonance));
}
juce::MouseEvent at(juce::Component& on, juce::Point<float> place, bool dragged) {
	auto const now = juce::Time::getCurrentTime();
	return {juce::Desktop::getInstance().getMainMouseSource(), place, juce::ModifierKeys::leftButtonModifier, 0, 0, 0, 0, 0, &on, &on, now, place, now, 1,
	        dragged};
}
void drag(juce::Component& on, juce::Point<float> from, juce::Point<float> by) {
	on.mouseDown(at(on, from, false));
	on.mouseDrag(at(on, from + by, true));
	on.mouseUp(at(on, from + by, true));
}
void picture(juce::Component& of, juce::File const& file) {
	file.deleteFile();
	juce::FileOutputStream out(file);
	check(juce::PNGImageFormat().writeImageToStream(of.createComponentSnapshot(of.getLocalBounds(), true, 2), out), "a picture, " + file.getFileName().toStdString());
}

void page(juce::File const& folder) {
	board_synth::Processor processor;
	auto& engine = processor.engine();
	processor.load(board_synth::Processor::kFirst);
	Page page(engine);
	check(shows(page, engine) && page.mode().getText() == "SVF_Band" && page.mode().getNumItems() == 7, "the page shows what the preset holds");
	picture(page, folder.getChildFile("page-as-loaded.png"));

	auto const moves = [&](std::string const& what, std::initializer_list<int> which, auto const& move) {
		auto const before = valuesOf(engine);
		move();
		auto const after = valuesOf(engine);
		std::string moved;
		bool right = true;
		for (int i = 0; i < Page::kParts; i++) {
			bool const did = before[size_t(i)] != after[size_t(i)];
			moved += did ? std::string(" ") + kNames[i] : "";
			right = right && did == (std::ranges::find(which, i) != which.end());
		}
		check(right && shows(page, engine), what + " moves" + (moved.empty() ? " nothing" : moved) + ", and every control shows it");
	};
	for (int i = Page::kFrequency; i < Page::kParts; i++) {
		moves(std::string("the knob ") + kNames[i], {i}, [&] { page.knob(Page::Part(i)).slider().setValue(0.2 + 0.09 * i, juce::sendNotificationSync); });
	}
	moves("the list of modes", {Page::kMode}, [&] { page.mode().setSelectedItemIndex(1, juce::sendNotificationSync); });
	auto& graph = page.envelope();
	auto const points = [&] { return deluge::vst::ui::EnvelopeGraph::computeBreakpoints(graph.getParams(), graph.getLocalBounds().toFloat().reduced(1)); };
	moves("the graph's first point", {Page::kAttack}, [&] { drag(graph, points().attackPeak, {9, 0}); });
	moves("the graph's second point", {Page::kDecay, Page::kSustain}, [&] { drag(graph, points().decaySustain, {7, 5}); });
	moves("the graph's last point", {Page::kRelease}, [&] { drag(graph, points().releaseEnd, {-8, 0}); });
	moves("the curve", {Page::kFrequency}, [&] { drag(page.curve(), {60, 40}, {20, 0}); });
	picture(page, folder.getChildFile("page-turned.png"));

	std::string const saved = engine.preset();
	auto const turned = valuesOf(engine);
	check(processor.load(board_synth::Processor::kFirst) == deluq::Read::Ok && valuesOf(engine) != turned, "another sound is loaded");
	page.look();
	check(shows(page, engine), "a load moves the controls");
	check(processor.load(saved) == deluq::Read::Ok && valuesOf(engine) == turned, "the saved one brings the settings back");
	page.look();
	check(shows(page, engine), "and the controls");

	std::unique_ptr<juce::AudioProcessorEditor> const window(processor.createEditor());
	picture(*window, folder.getChildFile("window.png"));
}

/// A few notes while a hand turns the filter, then the envelope
void sound(juce::File const& folder) {
	constexpr int kBlock = 512, kBlocks = 44100 * 10 / kBlock;
	board_synth::Processor processor;
	processor.load(board_synth::Processor::kFirst);
	processor.prepareToPlay(44100, kBlock);
	Page page(processor.engine());
	juce::AudioBuffer<float> all(2, kBlock * kBlocks);
	all.clear();
	constexpr int kNotes[] = {36, 48, 43, 51, 36, 55, 46, 48};
	for (int i = 0; i < kBlocks; i++) {
		juce::MidiBuffer midi;
		if (i % 16 == 0) {
			midi.addEvent(juce::MidiMessage::noteOn(1, kNotes[i / 16 % 8], uint8_t(100)), 0);
		}
		if (i % 16 == 11) {
			midi.addEvent(juce::MidiMessage::noteOff(1, kNotes[i / 16 % 8]), 0);
		}
		double const part = double(i) / kBlocks;
		if (part > 0.2 && part < 0.6) {
			page.knob(Page::kFrequency).slider().setValue(0.5 + 0.35 * std::sin((part - 0.2) * 31.4), juce::sendNotificationSync);
		}
		if (part > 0.6) {
			page.knob(Page::kRelease).slider().setValue(part * 0.6, juce::sendNotificationSync);
			page.knob(Page::kAttack).slider().setValue((part - 0.6) * 0.9, juce::sendNotificationSync);
		}
		juce::AudioBuffer<float> block(all.getArrayOfWritePointers(), 2, i * kBlock, kBlock);
		processor.processBlock(block, midi);
	}
	float const loudest = all.getMagnitude(0, all.getNumSamples());
	check(loudest > 0.01f && loudest <= 1, "it sounds while it is turned; the loudest sample is " + std::to_string(loudest));
	auto const file = folder.getChildFile("plain-synth-turned.wav");
	file.deleteFile();
	juce::WavAudioFormat format;
	std::unique_ptr<juce::AudioFormatWriter> writer(format.createWriterFor(new juce::FileOutputStream(file), 44100, 2, 24, {}, 0));
	check(writer != nullptr && writer->writeFromAudioSampleBuffer(all, 0, all.getNumSamples()), "a WAV, " + file.getFileName().toStdString());
}
} // namespace

int main(int count, char** arguments) {
	if (count != 2) {
		return 2;
	}
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	auto const folder = juce::File::getCurrentWorkingDirectory().getChildFile(arguments[1]);
	folder.createDirectory();
	page(folder);
	sound(folder);
	return wrong > 0 ? 1 : 0;
}
