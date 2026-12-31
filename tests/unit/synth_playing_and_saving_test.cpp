#include "plugins/deluge_synth/SynthEditor.h"
#include "plugins/deluge_synth/SynthProcessor.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <algorithm>
#include <catch2/generators/catch_generators.hpp>
#include <fstream>
#include <iterator>
#include <string>
#include <thread>
#include <utility>
#include <vector>

using deluge::vst::SynthProcessor;

namespace {

std::string fixtureText(char const* name) {
	std::ifstream in(std::string(DELUGE_VST_FIXTURES_DIR) + "/" + name, std::ios::binary);
	return {std::istreambuf_iterator<char>(in), {}};
}

/// The preset as the plugin writes it once it has loaded it in peace
std::string settled(std::string const& xml) {
	SynthProcessor alone;
	REQUIRE(alone.loadDelugeXmlPreset(xml, "Settled") == Error::NONE);
	return alone.exportDelugeXmlPreset();
}

float block(SynthProcessor& plugin, juce::MidiBuffer& midi, int size = 512) {
	juce::AudioBuffer<float> audio(2, size);
	audio.clear();
	plugin.processBlock(audio, midi);
	midi.clear();
	return audio.getMagnitude(0, size);
}

float after(SynthProcessor& plugin, juce::MidiBuffer& midi, int blocks) {
	float level = 0.0f;
	for (int i = 0; i < blocks; ++i) {
		level = block(plugin, midi);
	}
	return level;
}

} // namespace

// The window's Copy and Save, or a host that saves while its audio is suspended, right after a preset was chosen
TEST_CASE("SynthGoldenAndStateTest: a preset the audio thread hasn't taken yet is exported as itself", "[ws4][state]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	auto const wanted = settled(fixtureText("fm_bass.xml"));

	SynthProcessor plugin;
	REQUIRE(plugin.loadDelugeXmlPreset(fixtureText("va_subtractive_lead.xml"), "Before") == Error::NONE);
	plugin.getApvts().getParameter("lpf_freq")->setValueNotifyingHost(0.2f);
	plugin.getApvts().getParameter("mpe_enabled")->setValueNotifyingHost(1.0f);
	plugin.prepareToPlay(44100.0, 512);
	REQUIRE(plugin.loadDelugeXmlPreset(fixtureText("fm_bass.xml"), "After") == Error::NONE); // and no block follows

	SECTION("untouched") {
		CHECK(settled(plugin.exportDelugeXmlPreset()) == wanted);
	}
	SECTION("with an arpeggiator pattern drawn meanwhile") {
		auto pattern = plugin.getArpNotePattern();
		plugin.setArpNotePattern(pattern);
		CHECK(settled(plugin.exportDelugeXmlPreset()) == wanted);
	}
	SECTION("in a project") {
		juce::MemoryBlock project;
		plugin.getStateInformation(project);
		SynthProcessor reopened;
		reopened.setStateInformation(project.getData(), static_cast<int>(project.getSize()));
		CHECK(reopened.exportDelugeXmlPreset() == wanted);
		// A preset without plugin settings turns MPE off when the audio thread takes it, so the project says so too
		CHECK(reopened.getApvts().getRawParameterValue("mpe_enabled")->load() < 0.5f);
	}
	plugin.releaseResources();
}

TEST_CASE("SynthGoldenAndStateTest: a pedal that is down stays down when the preset changes", "[ws4][midi]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	SynthProcessor plugin;
	plugin.prepareToPlay(44100.0, 512);
	juce::MidiBuffer midi;
	midi.addEvent(juce::MidiMessage::controllerEvent(1, 64, 127), 0);
	(void)block(plugin, midi);
	plugin.resetToInitPatch(); // a saw that sounds as long as it is held
	midi.addEvent(juce::MidiMessage::noteOn(1, 60, juce::uint8(100)), 0);
	(void)block(plugin, midi);
	midi.addEvent(juce::MidiMessage::noteOff(1, 60), 0);
	CHECK(after(plugin, midi, 172) > 0.001f);
	midi.addEvent(juce::MidiMessage::controllerEvent(1, 64, 0), 0);
	CHECK(after(plugin, midi, 344) < 0.001f);
	plugin.releaseResources();
}

TEST_CASE("SynthGoldenAndStateTest: a note ends however much MIDI comes before its note-off", "[ws4][midi]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	double const sampleRate = GENERATE(44100.0, 48000.0);
	int const size = GENERATE(512, 2048); // the second is larger than what the host announced
	bool const pedal = GENERATE(false, true);
	SynthProcessor plugin;
	plugin.prepareToPlay(sampleRate, 512);
	juce::MidiBuffer midi;
	midi.addEvent(juce::MidiMessage::noteOn(1, 60, juce::uint8(100)), 0);
	if (pedal) {
		midi.addEvent(juce::MidiMessage::controllerEvent(1, 64, 127), 1);
		midi.addEvent(juce::MidiMessage::noteOff(1, 60), 2);
	}
	CHECK(after(plugin, midi, 20) > 0.001f);
	for (int i = 0; i < 2000; ++i) {
		midi.addEvent(juce::MidiMessage::controllerEvent(1, 74, i % 128), i / 5);
	}
	midi.addEvent(pedal ? juce::MidiMessage::controllerEvent(1, 64, 0) : juce::MidiMessage::noteOff(1, 60), 450);
	(void)block(plugin, midi, size);
	CHECK(after(plugin, midi, 400) < 0.001f);
	plugin.releaseResources();
}

// Until the preset's values have reached the host, a knob that moves was moved by the player or by automation
TEST_CASE("SynthGoldenAndStateTest: a knob turned right after a preset was chosen keeps its place", "[ws4][state]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	SynthProcessor plugin;
	plugin.prepareToPlay(44100.0, 512);
	auto& host = plugin.getApvts();
	juce::MidiBuffer midi;
	(void)block(plugin, midi);
	REQUIRE(plugin.loadDelugeXmlPreset(fixtureText("fm_bass.xml"), "New") == Error::NONE);
	bool const taken = GENERATE(false, true);
	if (taken) {
		(void)block(plugin, midi);
	}
	host.getParameter("lpf_freq")->setValueNotifyingHost(0.3f);
	host.getParameter("reverb_room")->setValueNotifyingHost(0.9f);
	host.getParameter("mpe_enabled")->setValueNotifyingHost(1.0f);

	auto const check = [](SynthProcessor& p) {
		CHECK(p.getApvts().getParameter("lpf_freq")->getValue() == Catch::Approx(0.3f).margin(0.001));
		CHECK(p.getApvts().getParameter("reverb_room")->getValue() == Catch::Approx(0.9f).margin(0.001));
		CHECK(p.getApvts().getRawParameterValue("mpe_enabled")->load() >= 0.5f);
	};
	juce::MemoryBlock project;
	plugin.getStateInformation(project);
	SynthProcessor reopened;
	reopened.setStateInformation(project.getData(), static_cast<int>(project.getSize()));
	check(reopened);

	plugin.flushPendingPresetForTesting();
	(void)block(plugin, midi);
	check(plugin);
	// Everything else is the new preset's
	SynthProcessor untouched;
	REQUIRE(untouched.loadDelugeXmlPreset(fixtureText("fm_bass.xml"), "New") == Error::NONE);
	untouched.getApvts().getParameter("lpf_freq")->setValueNotifyingHost(0.3f);
	CHECK(plugin.exportDelugeXmlPreset() == untouched.exportDelugeXmlPreset());
	CHECK(reopened.exportDelugeXmlPreset() == untouched.exportDelugeXmlPreset());
	plugin.releaseResources();
}

TEST_CASE("SynthGoldenAndStateTest: the window doesn't undo a knob turned after a preset has settled", "[ws4][gui]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	SynthProcessor plugin;
	std::unique_ptr<juce::AudioProcessorEditor> const editor(plugin.createEditor());
	REQUIRE(plugin.loadDelugeXmlPreset(fixtureText("fm_bass.xml"), "New") == Error::NONE);
	plugin.getApvts().getParameter("lpf_freq")->setValueNotifyingHost(0.3f);
	dynamic_cast<deluge::vst::SynthEditor&>(*editor).refreshForTesting();
	CHECK(plugin.getApvts().getParameter("lpf_freq")->getValue() == Catch::Approx(0.3f).margin(0.001));
}

TEST_CASE("SynthGoldenAndStateTest: a preset plays its own arpeggiator pattern", "[ws4][arp]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	SynthProcessor maker;
	maker.getApvts().getParameter("arp_mode")->setValueNotifyingHost(1.0f);
	auto* const noteMode = dynamic_cast<juce::AudioParameterChoice*>(maker.getApvts().getParameter("arp_note_mode"));
	REQUIRE(noteMode != nullptr);
	*noteMode = noteMode->choices.indexOf("Pattern");
	REQUIRE(noteMode->getCurrentChoiceName() == "Pattern");
	std::array<int8_t, PATTERN_MAX_BUFFER_SIZE> backwards{};
	maker.setArpNotePattern(backwards);
	auto const preset = maker.exportDelugeXmlPreset();

	auto const play = [&](bool setAgain) {
		SynthProcessor plugin;
		std::array<int8_t, PATTERN_MAX_BUFFER_SIZE> forwards{};
		for (std::size_t i = 0; i < forwards.size(); ++i) {
			forwards[i] = static_cast<int8_t>(i);
		}
		plugin.setArpNotePattern(forwards);
		plugin.prepareToPlay(44100.0, 512);
		REQUIRE(plugin.loadDelugeXmlPreset(preset, "Pattern") == Error::NONE);
		plugin.flushPendingPresetForTesting();
		REQUIRE(plugin.getArpNotePattern() == backwards);
		if (setAgain) {
			plugin.setArpNotePattern(backwards);
		}
		juce::MidiBuffer midi;
		for (int note : {48, 55, 72}) {
			midi.addEvent(juce::MidiMessage::noteOn(1, note, juce::uint8(100)), 0);
		}
		std::vector<float> sound;
		juce::AudioBuffer<float> audio(2, 512);
		for (int i = 0; i < 170; ++i) {
			plugin.processBlock(audio, midi);
			midi.clear();
			sound.insert(sound.end(), audio.getReadPointer(0), audio.getReadPointer(0) + 512);
		}
		plugin.releaseResources();
		return sound;
	};
	CHECK(play(false) == play(true));
}

// The audio thread may look for a new preset just before it arrives, and find the cable made for it a moment later
TEST_CASE("SynthGoldenAndStateTest: a cable made right after a preset was chosen reaches the sound", "[ws4][matrix]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	SynthProcessor plugin;
	plugin.prepareToPlay(44100.0, 512);
	juce::MidiBuffer midi;
	(void)block(plugin, midi);
	auto& bridge = plugin.getPatchCableBridge();

	ParamDescriptor destination;
	destination.setToHaveParamOnly(deluge::modulation::params::LOCAL_PAN);
	deluge::vst::ModCommand cable;
	cable.kind = deluge::vst::ModCommand::Kind::UpsertCable;
	cable.from = PatchSource::RANDOM;
	cable.destDescriptor = destination.data;
	cable.amountQ31 = 300000000;
	cable.seq = 1;
	cable.presetGen = bridge.readSnapshot().presetGen + 1; // the preset that comes next
	REQUIRE(bridge.pushCommand(cable));
	(void)block(plugin, midi); // finds the cable, but no preset yet
	plugin.resetToInitPatch();
	(void)block(plugin, midi);

	auto const live = bridge.readSnapshot();
	REQUIRE(live.presetGen == cable.presetGen);
	bool found = false;
	for (std::size_t i = 0; i < live.numCables; ++i) {
		found = found || live.cables[i].source == PatchSource::RANDOM;
	}
	CHECK(found);
	plugin.releaseResources();
}

TEST_CASE("SynthGoldenAndStateTest: an offline render in very large blocks finishes and is whole", "[ws4][resample]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	constexpr int kSize = 65536;
	SynthProcessor plugin;
	plugin.prepareToPlay(48000.0, kSize);
	juce::MidiBuffer midi;
	midi.addEvent(juce::MidiMessage::noteOn(1, 60, juce::uint8(100)), 0);
	juce::AudioBuffer<float> audio(2, kSize);
	plugin.processBlock(audio, midi);
	for (int start = 4096; start < kSize; start += 4096) {
		CHECK(audio.getMagnitude(0, start, 4096) > 0.001f);
	}
	plugin.releaseResources();
}

TEST_CASE("SynthGoldenAndStateTest: a stutter ends when the preset changes", "[ws4][stutter]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	SynthProcessor plugin;
	plugin.prepareToPlay(44100.0, 512);
	juce::MidiBuffer midi;
	midi.addEvent(juce::MidiMessage::noteOn(1, 60, juce::uint8(100)), 0);
	(void)after(plugin, midi, 20);
	plugin.getApvts().getParameter("stutter_trig")->setValueNotifyingHost(1.0f);
	REQUIRE(after(plugin, midi, 100) > 0.001f);
	plugin.resetToInitPatch(); // and nobody plays
	plugin.flushPendingPresetForTesting();
	CHECK(after(plugin, midi, 100) < 0.001f);
	plugin.releaseResources();
}

TEST_CASE("SynthGoldenAndStateTest: filter modes that a synth mode changes reach the host without a window",
          "[ws4][state]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	SynthProcessor plugin;
	plugin.prepareToPlay(44100.0, 512);
	juce::Timer::callPendingTimersSynchronously();
	auto* const lpfMode = dynamic_cast<juce::AudioParameterChoice*>(plugin.getApvts().getParameter("lpf_mode"));
	auto* const synthMode = dynamic_cast<juce::AudioParameterChoice*>(plugin.getApvts().getParameter("synth_mode"));
	REQUIRE(lpfMode != nullptr);
	REQUIRE(synthMode != nullptr);
	int const before = lpfMode->getIndex();
	*synthMode = synthMode->choices.indexOf("FM");
	std::thread([&] {
		juce::MidiBuffer midi;
		(void)block(plugin, midi);
	}).join();
	for (int i = 0; i < 50 && lpfMode->getIndex() == before; ++i) {
		juce::Thread::sleep(10);
		juce::Timer::callPendingTimersSynchronously();
	}
	CHECK(lpfMode->getIndex() != before);
	plugin.releaseResources();
}

TEST_CASE("SynthGoldenAndStateTest: Freeverb keeps the reverb filter settings it doesn't use", "[ws4][state][reverb]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	SynthProcessor plugin;
	plugin.prepareToPlay(44100.0, 512);
	juce::MidiBuffer midi;
	plugin.getApvts().getParameter("reverb_model")->setValueNotifyingHost(0.0f);
	plugin.getApvts().getParameter("reverb_hpf")->setValueNotifyingHost(0.3f);
	plugin.getApvts().getParameter("reverb_lpf")->setValueNotifyingHost(0.6f);
	(void)block(plugin, midi);
	juce::MemoryBlock project;
	plugin.getStateInformation(project);
	SynthProcessor reopened;
	reopened.setStateInformation(project.getData(), static_cast<int>(project.getSize()));
	reopened.prepareToPlay(44100.0, 512);
	(void)block(reopened, midi);
	reopened.flushPendingPresetForTesting();
	CHECK(reopened.getApvts().getParameter("reverb_hpf")->getValue() == Catch::Approx(0.3f).margin(0.001));
	CHECK(reopened.getApvts().getParameter("reverb_lpf")->getValue() == Catch::Approx(0.6f).margin(0.001));
	plugin.releaseResources();
	reopened.releaseResources();
}

TEST_CASE("SynthGoldenAndStateTest: the reverb dips with the sound's sidechain", "[ws4][reverb][sidechain]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	// The quietest and the loudest block in the half second after a second note hits the sidechain
	auto const dip = [](float duck) {
		SynthProcessor plugin;
		plugin.prepareToPlay(44100.0, 512);
		plugin.getApvts().getParameter("reverb_amount")->setValueNotifyingHost(1.0f);
		plugin.getApvts().getParameter("sidechain_duck")->setValueNotifyingHost(duck);
		ParamDescriptor volume{};
		volume.setToHaveParamOnly(deluge::modulation::params::GLOBAL_VOLUME_POST_REVERB_SEND);
		REQUIRE(plugin.pushModCommand(PatchSource::SIDECHAIN, volume.data, 1 << 30)); // all the way down
		juce::MidiBuffer midi;
		midi.addEvent(juce::MidiMessage::noteOn(1, 48, juce::uint8(100)), 0);
		(void)after(plugin, midi, 100);
		midi.addEvent(juce::MidiMessage::noteOn(1, 60, juce::uint8(100)), 0);
		float quietest = 1.0f;
		float loudest = 0.0f;
		for (int i = 0; i < 43; ++i) {
			float const level = block(plugin, midi);
			quietest = std::min(quietest, level);
			loudest = std::max(loudest, level);
		}
		plugin.releaseResources();
		return std::pair{quietest, loudest};
	};
	auto const [quietest, loudest] = dip(1.0f);
	REQUIRE(loudest > 0.01f);
	CHECK(quietest < 0.02f * loudest); // dry sound and reverb are both down
	auto const [steady, top] = dip(0.0f);
	CHECK(steady > 0.2f * top);
}
