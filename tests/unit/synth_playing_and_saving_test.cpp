#include "plugins/deluq/deluge_screens/SynthEditor.h"
#include "tests/deluge_synth/SynthProcessor.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include "dsp/reverb/freeverb/freeverb.hpp"
#include <algorithm>
#include <chrono>
#include <memory>
#include <catch2/generators/catch_generators.hpp>
#include <fstream>
#include <future>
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

// The arpeggiator plays other notes than the keys, so a key that is let go after it was switched off finds none of them
TEST_CASE("SynthGoldenAndStateTest: no note hangs when the arpeggiator is switched while keys are held", "[ws4][arp]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	char const* const id = GENERATE("arp_mode", "arp_bypass");
	bool const mono = GENERATE(false, true);
	SynthProcessor plugin;
	plugin.prepareToPlay(44100.0, 512);
	plugin.getApvts().getParameter("arp_octaves")->setValueNotifyingHost(1.0f);
	plugin.getApvts().getParameter("arp_mode")->setValueNotifyingHost(1.0f);
	if (mono) {
		auto* const polyphony = plugin.getApvts().getParameter("polyphony");
		polyphony->setValueNotifyingHost(polyphony->convertTo0to1(static_cast<float>(util::to_underlying(PolyphonyMode::MONO))));
	}
	juce::MidiBuffer midi;
	(void)block(plugin, midi);
	midi.addEvent(juce::MidiMessage::noteOn(1, 60, juce::uint8(100)), 0);
	midi.addEvent(juce::MidiMessage::noteOn(1, 64, juce::uint8(100)), 0);
	for (int i = 0; i < 400 && plugin.getActiveVoiceCount() == 0; ++i) {
		(void)block(plugin, midi, 64);
	}
	(void)after(plugin, midi, 40);
	for (int i = 0; i < 400 && plugin.getActiveVoiceCount() == 0; ++i) {
		(void)block(plugin, midi, 64);
	}
	REQUIRE(plugin.getActiveVoiceCount() > 0);
	plugin.getApvts().getParameter(id)->setValueNotifyingHost(id == std::string("arp_mode") ? 0.0f : 1.0f);
	(void)block(plugin, midi);
	midi.addEvent(juce::MidiMessage::noteOff(1, 60), 0);
	midi.addEvent(juce::MidiMessage::noteOff(1, 64), 0);
	(void)after(plugin, midi, 1000);
	CHECK(plugin.getActiveVoiceCount() == 0);
	plugin.releaseResources();
}

TEST_CASE("SynthGoldenAndStateTest: filters switched on in FM are still on when the project is opened", "[ws4][state]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	SynthProcessor plugin;
	plugin.prepareToPlay(44100.0, 512);
	juce::MidiBuffer midi;
	(void)block(plugin, midi);
	auto const choose = [&](char const* id, int choice) {
		auto* const parameter = plugin.getApvts().getParameter(id);
		parameter->setValueNotifyingHost(parameter->convertTo0to1(static_cast<float>(choice)));
		(void)block(plugin, midi);
		for (int i = 0; i < 50 && plugin.getParamBridge().hasPendingModeSync(); ++i) {
			juce::Thread::sleep(10);
			juce::Timer::callPendingTimersSynchronously();
		}
		(void)block(plugin, midi);
	};
	choose("synth_mode", util::to_underlying(SynthMode::FM));
	REQUIRE(plugin.getApvts().getRawParameterValue("lpf_mode")->load() == 5.0f); // FM starts with both off
	choose("lpf_mode", 1);
	choose("hpf_mode", 2);
	juce::MemoryBlock project;
	plugin.getStateInformation(project);
	SynthProcessor reopened;
	reopened.setStateInformation(project.getData(), static_cast<int>(project.getSize()));
	CHECK(reopened.getApvts().getRawParameterValue("lpf_mode")->load() == 1.0f);
	CHECK(reopened.getApvts().getRawParameterValue("hpf_mode")->load() == 2.0f);
	plugin.releaseResources();
}

TEST_CASE("SynthGoldenAndStateTest: a note that sounds takes on all of the unison at once", "[ws4][unison]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	char const* const preset = GENERATE("va_subtractive_lead.xml", "fm_bass.xml", "dx7_epiano.xml");
	SynthProcessor plugin;
	REQUIRE(plugin.loadDelugeXmlPreset(fixtureText(preset), "Unison") == Error::NONE);
	plugin.prepareToPlay(44100.0, 512);
	juce::MidiBuffer midi;
	auto* const unison = plugin.getApvts().getParameter("unison_num");
	unison->setValueNotifyingHost(0.0f);
	(void)block(plugin, midi);
	midi.addEvent(juce::MidiMessage::noteOn(1, 60, juce::uint8(100)), 0);
	(void)after(plugin, midi, 4);
	unison->setValueNotifyingHost(1.0f);
	CHECK(after(plugin, midi, 8) > 0.0001f);
	midi.addEvent(juce::MidiMessage::noteOff(1, 60), 0);
	(void)after(plugin, midi, 8);
	plugin.releaseResources();
}

// The engine reused the memory of an earlier key for the new one, and took that key's note for one that was due
TEST_CASE("SynthGoldenAndStateTest: a key that probability skips is no other note", "[ws4][arp]") {
	deluge::vst::EngineContext context;
	deluge::vst::ScopedEngineContext const scope(context);
	Arpeggiator arpeggiator;
	ArpeggiatorSettings settings;
	settings.mode = ArpMode::OFF;
	settings.noteProbability = 0;
	std::array<int16_t, kNumExpressionDimensions> const mpe{};
	auto const press = [&](int32_t note) {
		ArpReturnInstruction instruction;
		arpeggiator.noteOn(&settings, note, 100, &instruction, 0, mpe.data());
		return static_cast<ArpNote*>(arpeggiator.notes.getElementAddress(arpeggiator.notes.getNumElements() - 1));
	};
	(void)press(60);
	ArpNote* const earlier = press(64);
	earlier->noteCodeOnPostArp[0] = 70;
	earlier->noteStatus[0] = ArpNoteStatus::PENDING;
	arpeggiator.notes.deleteAtIndex(1);
	ArpNote const* const key = press(65);
	CHECK(key->noteCodeOnPostArp[0] == ARP_NOTE_NONE);
	CHECK(key->noteStatus[0] == ArpNoteStatus::OFF);
}

// Sync only sets how fast the sidechain moves on the hardware. The notes make it dip.
TEST_CASE("SynthGoldenAndStateTest: a synced sidechain dips at the notes, not at every beat", "[ws4][sidechain]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	struct Transport final : juce::AudioPlayHead {
		double ppq = 0.0;
		juce::Optional<PositionInfo> getPosition() const override {
			PositionInfo info;
			info.setBpm(120.0);
			info.setPpqPosition(ppq);
			info.setIsPlaying(true);
			return info;
		}
	} transport;
	SynthProcessor plugin;
	plugin.setPlayHead(&transport);
	plugin.prepareToPlay(44100.0, 512);
	plugin.getApvts().getParameter("sidechain_duck")->setValueNotifyingHost(1.0f);
	auto* const sync = plugin.getApvts().getParameter("sidechain_sync");
	sync->setValueNotifyingHost(sync->convertTo0to1(5.0f)); // eighths
	ParamDescriptor volume{};
	volume.setToHaveParamOnly(deluge::modulation::params::GLOBAL_VOLUME_POST_REVERB_SEND);
	REQUIRE(plugin.pushModCommand(PatchSource::SIDECHAIN, volume.data, 1 << 30));
	juce::MidiBuffer midi;
	auto const quietestAndLoudest = [&](int blocks) {
		std::pair<float, float> levels{1.0f, 0.0f};
		for (int i = 0; i < blocks; ++i) {
			float const level = block(plugin, midi);
			transport.ppq += 512.0 / 44100.0 * 2.0;
			levels = {std::min(levels.first, level), std::max(levels.second, level)};
		}
		return levels;
	};
	midi.addEvent(juce::MidiMessage::noteOn(1, 48, juce::uint8(100)), 0);
	(void)quietestAndLoudest(172);
	auto const [held, heldTop] = quietestAndLoudest(86);
	REQUIRE(heldTop > 0.01f);
	CHECK(held > 0.2f * heldTop);
	midi.addEvent(juce::MidiMessage::noteOn(1, 60, juce::uint8(100)), 0);
	auto const [dipped, top] = quietestAndLoudest(43);
	CHECK(dipped < 0.05f * top);
	plugin.setPlayHead(nullptr);
	plugin.releaseResources();
}

TEST_CASE("SynthGoldenAndStateTest: the arpeggiator is silent once every key is up", "[ws4][arp]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	SynthProcessor plugin;
	plugin.prepareToPlay(44100.0, 512);
	plugin.getApvts().getParameter("env1_release")->setValueNotifyingHost(0.0f);
	plugin.getApvts().getParameter("arp_gate")->setValueNotifyingHost(1.0f);
	// The lowest key sounds in place of the one whose turn it is
	plugin.getApvts().getParameter("arp_bass_prob")->setValueNotifyingHost(1.0f);
	plugin.getApvts().getParameter("arp_mode")->setValueNotifyingHost(1.0f);
	juce::MidiBuffer midi;
	(void)block(plugin, midi);
	std::array<int, 4> keys{60, 64, 67, 71};
	int hanging = 0;
	for (int round = 0; round < 96; ++round) {
		std::next_permutation(keys.begin(), keys.end());
		for (int const key : keys) {
			midi.addEvent(juce::MidiMessage::noteOn(1, key, juce::uint8(100)), 0);
		}
		(void)after(plugin, midi, 5 + 7 * (round % 11));
		for (int const key : keys) {
			midi.addEvent(juce::MidiMessage::noteOff(1, key), 0);
			(void)block(plugin, midi, 1 + round % 3);
		}
		(void)after(plugin, midi, 60);
		hanging += plugin.getActiveVoiceCount();
	}
	CHECK(hanging == 0);
	plugin.releaseResources();
}

TEST_CASE("SynthGoldenAndStateTest: a key let go in a bypassed or empty block doesn't sound on", "[ws4][midi]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	bool const bypassed = GENERATE(false, true);
	double const sampleRate = GENERATE(44100.0, 48000.0);
	SynthProcessor plugin;
	plugin.prepareToPlay(sampleRate, 512);
	juce::MidiBuffer midi;
	midi.addEvent(juce::MidiMessage::noteOn(1, 60, juce::uint8(100)), 0);
	REQUIRE(after(plugin, midi, 20) > 0.001f);
	midi.addEvent(juce::MidiMessage::noteOff(1, 60), 0);
	juce::AudioBuffer<float> audio(2, bypassed ? 512 : 0);
	if (bypassed) {
		plugin.processBlockBypassed(audio, midi);
		CHECK(audio.getMagnitude(0, 512) == 0.0f);
	}
	else {
		plugin.processBlock(audio, midi);
	}
	midi.clear();
	(void)after(plugin, midi, 1000);
	CHECK(plugin.getActiveVoiceCount() == 0);
	plugin.releaseResources();
}

// The sanitizers stop here if the constructor counts with members that have no value yet
TEST_CASE("SynthGoldenAndStateTest: Freeverb starts the same whatever its memory held", "[ws4][reverb]") {
	using deluge::dsp::reverb::Freeverb;
	auto const memory = std::make_unique<std::byte[]>(sizeof(Freeverb) + alignof(Freeverb));
	std::fill_n(memory.get(), sizeof(Freeverb) + alignof(Freeverb), std::byte{0xCF}); // about -7e9 as a float
	void* place = memory.get();
	std::size_t space = sizeof(Freeverb) + alignof(Freeverb);
	auto* const reverb = new (std::align(alignof(Freeverb), sizeof(Freeverb), place, space)) Freeverb;
	Freeverb const other;
	CHECK(reverb->getRoomSize() == other.getRoomSize());
	CHECK(reverb->getDamping() == other.getDamping());
	reverb->~Freeverb();
}

// Live and others may ask for the state, or stop the plugin, as soon as they hear of a new delay
TEST_CASE("SynthGoldenAndStateTest: a host can save while it is told of a new delay", "[ws4][state][latency]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	SynthProcessor plugin;
	struct : juce::AudioProcessorListener {
		void audioProcessorParameterChanged(juce::AudioProcessor*, int, float) override {}
		void audioProcessorChanged(juce::AudioProcessor* p, ChangeDetails const& details) override {
			if (!details.latencyChanged) {
				return;
			}
			++times;
			saving = std::async(std::launch::async, [p] {
				juce::MemoryBlock project;
				p->getStateInformation(project);
			});
			saved = saving.wait_for(std::chrono::seconds(5)) == std::future_status::ready;
		}
		std::future<void> saving; // on its own thread, so that a held lock fails the test and doesn't hang it
		int times{0};
		bool saved{false};
	} host;
	plugin.addListener(&host);
	plugin.prepareToPlay(48000.0, 512); // starts out with the delay of 44.1 kHz
	plugin.removeListener(&host);
	CHECK(host.times == 1);
	CHECK(host.saved);
	plugin.releaseResources();
}
