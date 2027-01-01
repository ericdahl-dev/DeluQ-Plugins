// What a second reader of the window found (Codex, December 30, 2026), each with the case that showed it, and its near relations. At the end
// what the wild session found.
#include "DeluqEditor.h"
#include "deluq_test_tools.h"
#include "host_shim/vst_state_envelope.h"
#include <atomic>
#include <catch2/generators/catch_generators.hpp>
#include <chrono>
#include <future>
#include <map>
#include <thread>

using namespace deluq_test;
using namespace deluq;

namespace {
std::string stateOf(std::string const& synth, std::string const& name) {
	SynthProcessor plugin;
	plugin.deluq().model.choosePreset(presetNamed(synth, name));
	return saved(plugin);
}
std::string unknown(std::string state) {
	return state.replace(state.find("\"drum\""), 6, "\"next\"");
}
int modelNamed(Model& model, std::string const& name) {
	auto const map = model.asked().map();
	auto const at = std::ranges::find(map, name, &Place::name);
	REQUIRE(at != map.end());
	return int(at - map.begin());
}
void run(SynthProcessor& plugin, Played& audio, juce::MidiBuffer& midi, int samples, int frames) {
	for (int i = 0; i < samples; i += frames) {
		audio.block(plugin, midi, frames);
	}
}
juce::MidiMessage on(int note) {
	return juce::MidiMessage::noteOn(1, note, juce::uint8(100));
}
int setIn(std::string const& state, int first) {
	int count = 0;
	for (int i = first; i <= 8; i++) {
		count += state.find("hostedControl" + std::to_string(i) + "=") != std::string::npos;
	}
	return count;
}
} // namespace

// ---- 2: what is open when the sound changes under it

TEST_CASE("DeluQ window: a list and the map close when the host loads another sound", "[deluq][window][review]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	auto const acid = stateOf("303", "A02 ACID"), drum = stateOf("DRUM", "D02 SNARE");
	for (auto const& [kind, state] : std::vector<std::pair<Overlay::Kind, std::string>>{
	         {Overlay::Kind::Presets, acid}, {Overlay::Kind::Presets, unknown(drum)}, {Overlay::Kind::Map, acid}, {Overlay::Kind::Map, unknown(drum)}}) {
		SynthProcessor plugin;
		plugin.deluq().model.choosePreset(presetNamed("M24", "M02 SOFT BRASS"));
		DeluqEditor editor(plugin);
		auto& window = editor.window();
		window.overlay().open(kind, false);
		load(plugin, state);
		auto const name = plugin.deluq().model.name();
		window.overlay().choose(20); // before the window has looked again
		CHECK(plugin.deluq().model.name() == name);
		window.refresh();
		CHECK(window.overlay().kind() == Overlay::Kind::None);
	}
	SynthProcessor plugin;
	for (int const preset : {-1, int(presets().size()), 100000}) {
		plugin.deluq().model.choosePreset(preset);
		CHECK(plugin.deluq().model.name() == "T17 SOUNDTRACK");
	}
}

TEST_CASE("DeluQ window: a drag ends when the host loads another sound", "[deluq][window][review]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	SynthProcessor plugin;
	DeluqEditor editor(plugin);
	auto& control = editor.window().control(1);
	auto const event = [&](float y, bool dragged) {
		auto const now = juce::Time::getCurrentTime();
		return juce::MouseEvent(juce::Desktop::getInstance().getMainMouseSource(), {40, y}, juce::ModifierKeys::leftButtonModifier, 0, 0, 0, 0, 0, &control, &control,
		                        now, {40, 120}, now, 1, dragged);
	};
	Host host(plugin);
	control.mouseDown(event(120, false));
	control.mouseDrag(event(100, true));
	load(plugin, stateOf("DRUM", "D02 SNARE"));
	editor.window().refresh();
	CHECK_FALSE(control.isDragged());
	CHECK(std::ranges::count(host.heard, "2 ]") == 1);
	control.mouseDrag(event(60, true)); // the button is still down, but that was for the last sound
	control.mouseUp(event(60, true));
	CHECK_FALSE(plugin.deluq().knobs[1].word().set());
	CHECK(std::ranges::count(host.heard, "2 ]") == 1);
}

// ---- 3: a sound that can't be played, saved as it came

TEST_CASE("DeluQ: a state in the binary form for an unknown synth is kept to the byte, resized or not", "[deluq][saved][review]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	std::vector<deluge::vst::EmbeddedAudioAssetRecord> assets(1);
	assets[0].key = "SAMPLES/A.WAV";
	assets[0].data.assign(100, 7);
	std::string why;
	auto const framed = deluge::vst::serializeStateEnvelope(unknown(stateOf("DRUM", "D02 SNARE")), assets, &why);
	INFO(why);
	REQUIRE_FALSE(framed.empty());
	std::string const state(framed.begin(), framed.end());
	SynthProcessor plugin;
	load(plugin, state);
	REQUIRE(plugin.deluq().model.synth() == -1);
	CHECK(saved(plugin) == state);
	plugin.deluq().model.setWindowWidth(1440);
	CHECK(saved(plugin) == state);
}

// ---- 4, 5, 6: notes while a sound fades

TEST_CASE("DeluQ: a note kept for the next sound doesn't play after a restart", "[deluq][audio][review]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	SynthProcessor plugin;
	plugin.deluq().model.choosePreset(presetNamed("M24", "M13 TWO SINES"));
	plugin.prepareToPlay(44100.0, 128);
	Played audio;
	juce::MidiBuffer midi;
	midi.addEvent(on(45), 0);
	run(plugin, audio, midi, 20000, 128);
	plugin.deluq().model.choosePreset(presetNamed("M24", "M11 PIPES"));
	midi.addEvent(on(60), 10);
	audio.block(plugin, midi, 128);
	SECTION("released and prepared") {
		plugin.releaseResources();
	}
	SECTION("only prepared") {
	}
	plugin.prepareToPlay(48000.0, 256);
	run(plugin, audio, midi, 48000, 256); // what still sounds may end
	size_t const from = audio.audio.size();
	run(plugin, audio, midi, 48000, 256);
	CHECK(audio.loudest(from) < 0.0001f);
	plugin.releaseResources();
}

TEST_CASE("DeluQ: however much MIDI comes while a sound fades, no note hangs", "[deluq][audio][review]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	enum { NoteOff, PedalUp, AllNotesOff, AllSoundOff };
	for (int const end : {NoteOff, PedalUp, AllNotesOff, AllSoundOff}) {
		for (bool const manyNotes : {false, true}) {
			INFO(end << (manyNotes ? " after many notes" : " after many controllers"));
			SynthProcessor plugin;
			plugin.deluq().model.choosePreset(presetNamed("M24", "M13 TWO SINES"));
			plugin.prepareToPlay(44100.0, 32);
			Played audio;
			juce::MidiBuffer midi;
			midi.addEvent(on(45), 0);
			run(plugin, audio, midi, 20000, 32);
			REQUIRE(audio.loudest(20000) > 0.02f);
			plugin.deluq().model.choosePreset(presetNamed("M24", "M11 PIPES")); // which sounds as long as it is held
			if (end == PedalUp) {
				midi.addEvent(juce::MidiMessage::controllerEvent(1, 64, 127), 0);
			}
			midi.addEvent(on(60), 1);
			if (end == PedalUp) {
				midi.addEvent(juce::MidiMessage::noteOff(1, 60), 1);
			}
			audio.block(plugin, midi, 32);
			for (int block = 0; block < 5; block++) { // the fade lasts eight of these
				for (int i = 0; i < 480; i++) {
					midi.addEvent(manyNotes ? (i % 2 == 0 ? on(61 + i / 2 % 60) : juce::MidiMessage::noteOff(1, 61 + i / 2 % 60))
					              : i % 3 == 0 ? juce::MidiMessage::pitchWheel(1, 8192 + i)
					              : i % 3 == 1 ? juce::MidiMessage::controllerEvent(1, 74, i % 128)
					                           : juce::MidiMessage::channelPressureChange(1, i % 128),
					              i / 16);
				}
				audio.block(plugin, midi, 32);
			}
			midi.addEvent(juce::MidiMessage::pitchWheel(1, 8192), 0);
			midi.addEvent(end == NoteOff       ? juce::MidiMessage::noteOff(1, 60)
			              : end == PedalUp     ? juce::MidiMessage::controllerEvent(1, 64, 0)
			              : end == AllNotesOff ? juce::MidiMessage::allNotesOff(1)
			                                   : juce::MidiMessage::allSoundOff(1),
			              1);
			audio.block(plugin, midi, 32);
			run(plugin, audio, midi, 5 * 44100, 32);
			CHECK(audio.loudest(audio.audio.size() - 8820) < 0.0001f);
			if (end == PedalUp) { // and the pedal is up for the next note
				midi.addEvent(on(60), 0);
				run(plugin, audio, midi, 8820, 32);
				midi.addEvent(juce::MidiMessage::noteOff(1, 60), 0);
				run(plugin, audio, midi, 5 * 44100, 32);
				CHECK(audio.loudest(audio.audio.size() - 8820) < 0.0001f);
			}
			plugin.releaseResources();
		}
	}
}

TEST_CASE("DeluQ: a note while a sound fades has the next one's knobs, MODEL too", "[deluq][audio][m24][review]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	SynthProcessor plugin;
	auto& model = plugin.deluq().model;
	model.choosePreset(presetNamed("M24", "M13 TWO SINES"));
	plugin.prepareToPlay(44100.0, 2048);
	Played audio;
	juce::MidiBuffer midi;
	midi.addEvent(on(45), 0);
	run(plugin, audio, midi, 20480, 2048);
	model.choosePreset(presetNamed("M24", "M11 PIPES"));
	turn(plugin, 0, model.asked().mapValue(modelNamed(model, "KICK"))); // over in a moment, while PIPES goes on
	midi.addEvent(on(60), 100);
	run(plugin, audio, midi, 4 * 44100, 2048);
	CHECK(audio.loudest(audio.audio.size() - 8820) < 0.0005f);
	plugin.releaseResources();
}

// ---- 7: a hold of MODEL in which the window chose nothing

TEST_CASE("DeluQ: a hold of MODEL lets go of the others only for a model chosen in it", "[deluq][m24][review]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	Clock clock;
	SynthProcessor plugin;
	auto& model = plugin.deluq().model;
	auto& knobs = plugin.deluq().knobs;
	model.choosePreset(presetNamed("M24", "M02 SOFT BRASS"));
	for (int i = 1; i < 8; i++) {
		turn(plugin, i, .4f);
	}
	auto const count = [&] {
		int set = 0;
		for (int i = 1; i < 8; i++) {
			set += knobs[i].word().set();
		}
		return set;
	};
	float const there = model.asked().mapValue(5), elsewhere = model.asked().mapValue(9);
	clock += 1000;
	SECTION("the host moved it, and the window nothing") {
		model.begin(0);
		automate(plugin, 0, there);
		model.end(0);
		CHECK(count() == 7);
		CHECK_FALSE(model.offer());
		CHECK(model.mapPlace() == 5);
	}
	SECTION("the host moved it after the window") {
		model.begin(0);
		model.turn(0, there);
		automate(plugin, 0, elsewhere);
		model.end(0);
		CHECK(count() == 7);
		CHECK(model.mapPlace() == 9);
	}
	SECTION("the window had the last word") {
		model.begin(0);
		automate(plugin, 0, elsewhere);
		model.turn(0, there);
		model.end(0);
		CHECK(count() == 0);
		CHECK(model.offer());
	}
}

// Found by the wild session: the host moved MODEL while the window worked the places out, and moved it back
TEST_CASE("DeluQ: an unset knob comes to stand where the model has it, whatever came between", "[deluq][m24][review]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	Clock clock;
	SynthProcessor plugin;
	auto& model = plugin.deluq().model;
	model.choosePreset(presetNamed("M24", "M02 SOFT BRASS"));
	model.tick();
	float const own = plugin.getParameters()[1]->getValue();
	plugin.deluq().knobs[1].show(own > .5f ? .1f : .9f);
	Host host(plugin);
	clock += 600;
	model.tick();
	clock += 600;
	model.tick();
	CHECK(plugin.getParameters()[1]->getValue() == own);
	host.heard.clear();
	clock += 600;
	model.tick();
	CHECK(host.heard.empty());
}

// ---- 8: a save from another thread

TEST_CASE("DeluQ: a save on another thread has a change of MODEL whole or not at all", "[deluq][saved][m24][review]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	SynthProcessor plugin;
	auto& model = plugin.deluq().model;
	model.choosePreset(presetNamed("M24", "M02 SOFT BRASS"));
	std::map<int, int> seen;
	for (int round = 0; round < 150; round++) {
		for (int i = 1; i < 8; i++) {
			turn(plugin, i, .4f);
		}
		std::atomic<bool> started{false}, done{false};
		std::vector<std::string> states;
		std::thread host([&] {
			while (!done) {
				states.push_back(saved(plugin));
				started = true;
			}
			states.push_back(saved(plugin));
		});
		while (!started) {
		}
		model.chooseModel((round + 1) % 21);
		done = true;
		host.join();
		for (auto const& state : states) {
			seen[setIn(state, 2)]++;
		}
	}
	CHECK(seen.size() == 2);
	CHECK(seen.contains(0));
	CHECK(seen.contains(7));
}

TEST_CASE("DeluQ: no lock is held while the host is told", "[deluq][saved][review]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	SynthProcessor plugin;
	struct Saving final : juce::AudioProcessorListener { // a host that waits for a save on another thread whenever it hears something
		explicit Saving(SynthProcessor& its) : plugin(its) { plugin.addListener(this); }
		~Saving() override { plugin.removeListener(this); }
		void audioProcessorParameterChanged(juce::AudioProcessor*, int, float) override { save(); }
		void audioProcessorChanged(juce::AudioProcessor*, ChangeDetails const& details) override {
			if (details.latencyChanged) {
				save();
			}
		}
		void audioProcessorParameterChangeGestureBegin(juce::AudioProcessor*, int) override { save(); }
		void audioProcessorParameterChangeGestureEnd(juce::AudioProcessor*, int) override { save(); }
		void save() {
			if (!blocked) {
				times++;
				saves.push_back(std::async(std::launch::async, [this] { return saved(plugin); }));
				blocked = saves.back().wait_for(std::chrono::seconds(2)) != std::future_status::ready;
			}
		}
		SynthProcessor& plugin;
		std::vector<std::future<std::string>> saves;
		int times = 0;
		bool blocked = false;
	} host(plugin);
	auto& model = plugin.deluq().model;
	auto const check = [&](char const* what) {
		INFO(what);
		CHECK(host.times > 0);
		CHECK_FALSE(host.blocked);
		host.times = 0;
	};
	model.choosePreset(presetNamed("M24", "M02 SOFT BRASS"));
	check("a preset");
	turn(plugin, 1, .9f);
	check("a knob");
	for (int i = 1; i < 8; i++) {
		turn(plugin, i, .4f);
	}
	host.saves.clear();
	host.times = 0;
	model.chooseModel(4);
	check("a model");
	for (auto& save : host.saves) { // the new model without the last one's knobs, or the last one with all
		CHECK(setIn(save.get(), 2) == 0);
	}
	model.putBack();
	check("Put back");
	model.letGo(1);
	check("let go");
	model.chooseSynth(1);
	check("a synth");
	plugin.prepareToPlay(48000.0, 512); // starts out with the delay of 44.1 kHz
	check("a new delay");
	plugin.releaseResources();
}

// ---- 10: what the host has

TEST_CASE("DeluQ knobs: the host is told when the value it has differs, though it set that one itself", "[deluq][knobs][review]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	Clock clock;
	SynthProcessor plugin;
	auto& model = plugin.deluq().model;
	int const snare = presetNamed("DRUM", "D02 SNARE");
	model.choosePreset(snare);
	float const own = plugin.getParameters()[0]->getValue();
	clock += 1000;
	Host host(plugin);
	auto const isTold = [&] {
		bool const told = std::ranges::count(host.heard, "1 =") > 0 && host.values[0] == own;
		host.heard.clear();
		return told;
	};
	automate(plugin, 0, .8f);
	model.choosePreset(snare);
	CHECK(isTold());
	model.choosePreset(snare); // it has it now
	CHECK_FALSE(isTold());
	clock += 1000;
	automate(plugin, 0, .8f);
	load(plugin, stateOf("DRUM", "D02 SNARE"));
	CHECK(isTold());
}

// ---- 1, 9 and their kin, cured in the shared code: that they are for DeluQ as well, with its fade and its knobs

TEST_CASE("DeluQ: a save before the audio thread has the next preset is that preset whole, with a knob turned on it", "[deluq][saved][review]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	std::ifstream in(std::string(DELUGE_VST_FIXTURES_DIR) + "/deluq_saved_drum.xml", std::ios::binary); // a filter and a delay of its own
	std::string const before{std::istreambuf_iterator<char>(in), {}};
	int const acid = presetNamed("303", "A02 ACID");
	SynthProcessor other;
	other.deluq().model.choosePreset(acid);
	turn(other, 0, .25f);
	auto const wanted = other.exportDelugeXmlPreset();

	SynthProcessor plugin;
	load(plugin, before);
	plugin.prepareToPlay(44100.0, 128);
	Played audio;
	juce::MidiBuffer midi;
	SECTION("the host's audio stands still") {
		plugin.deluq().model.choosePreset(acid);
		turn(plugin, 0, .25f);
	}
	SECTION("the last sound still fades") {
		midi.addEvent(on(60), 0);
		run(plugin, audio, midi, 1280, 128);
		REQUIRE(audio.loudest() > 0.001f);
		plugin.deluq().model.choosePreset(acid);
		turn(plugin, 0, .25f);
		audio.block(plugin, midi, 128);
	}
	SECTION("the audio thread has it, and the message thread has not looked since") {
		plugin.deluq().model.choosePreset(acid);
		turn(plugin, 0, .25f);
		run(plugin, audio, midi, 4096, 128);
	}
	CHECK(plugin.exportDelugeXmlPreset() == wanted);
	CHECK(plugin.deluq().model.name() == "A02 ACID");
	plugin.releaseResources();
	CHECK(plugin.exportDelugeXmlPreset() == wanted);
}

TEST_CASE("DeluQ: the pedal held through a change of sound holds the next one's notes, and lets go of them", "[deluq][audio][review]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	bool const byUnknown = GENERATE(false, true), playing = GENERATE(false, true), upInFade = GENERATE(false, true);
	INFO((byUnknown ? "by way of a sound that can't be played, " : "") << (playing ? "while one plays" : "in silence") << (upInFade ? ", up in the fade" : ""));
	SynthProcessor plugin;
	auto& model = plugin.deluq().model;
	model.choosePreset(presetNamed("M24", "M13 TWO SINES"));
	plugin.prepareToPlay(44100.0, 64);
	Played audio;
	juce::MidiBuffer midi;
	auto const pedal = [&](bool down) { midi.addEvent(juce::MidiMessage::controllerEvent(1, 64, down ? 127 : 0), 0); };
	if (byUnknown) {
		load(plugin, unknown(stateOf("DRUM", "D02 SNARE")));
	}
	pedal(true);
	if (playing) {
		midi.addEvent(on(45), 1);
	}
	run(plugin, audio, midi, 8192, 64);
	model.choosePreset(presetNamed("M24", "M11 PIPES"));
	if (upInFade) {
		pedal(false);
	}
	audio.block(plugin, midi, 64);
	run(plugin, audio, midi, 1024, 64);
	midi.addEvent(on(60), 0);
	run(plugin, audio, midi, 4096, 64);
	midi.addEvent(juce::MidiMessage::noteOff(1, 60), 0);
	run(plugin, audio, midi, 4 * 44100, 64);
	float const held = audio.loudest(audio.audio.size() - 8820);
	if (upInFade) {
		CHECK(held < 0.0001f);
	}
	else {
		CHECK(held > 0.005f);
		pedal(false);
		run(plugin, audio, midi, 4 * 44100, 64);
		CHECK(audio.loudest(audio.audio.size() - 8820) < 0.0001f);
	}
	plugin.releaseResources();
}

// ---- What the wild session found: notes that never ended, cured in DeluQ (its pull request 390)

TEST_CASE("DeluQ: what is let go in a bypassed or an empty block doesn't sound on", "[deluq][audio][review]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	enum { Nothing, NoteOff, PedalUp, AllNotesOff };
	bool const bypassed = GENERATE(false, true), fading = GENERATE(false, true);
	int const end = GENERATE(int(Nothing), int(NoteOff), int(PedalUp), int(AllNotesOff));
	double const rate = GENERATE(44100.0, 48000.0);
	INFO((bypassed ? "bypassed" : "empty") << (fading ? ", while the last sound fades" : "") << ", end " << end << ", at " << rate);
	SynthProcessor plugin;
	auto& model = plugin.deluq().model;
	model.choosePreset(presetNamed("M24", fading ? "M13 TWO SINES" : "M11 PIPES")); // PIPES sounds as long as it is held
	plugin.prepareToPlay(rate, 64);
	Played audio;
	juce::MidiBuffer midi;
	if (fading) {
		midi.addEvent(on(45), 0);
		run(plugin, audio, midi, 8192, 64);
		midi.addEvent(juce::MidiMessage::noteOff(1, 45), 0);
		model.choosePreset(presetNamed("M24", "M11 PIPES"));
	}
	if (end == PedalUp) {
		midi.addEvent(juce::MidiMessage::controllerEvent(1, 64, 127), 0);
	}
	midi.addEvent(on(60), 1);
	if (end == PedalUp) {
		midi.addEvent(juce::MidiMessage::noteOff(1, 60), 2);
	}
	run(plugin, audio, midi, fading ? 64 : 20000, 64);
	REQUIRE(audio.loudest() > 0.001f);

	if (end != Nothing) {
		midi.addEvent(end == NoteOff   ? juce::MidiMessage::noteOff(1, 60)
		              : end == PedalUp ? juce::MidiMessage::controllerEvent(1, 64, 0)
		                               : juce::MidiMessage::allNotesOff(1),
		              0);
	}
	juce::AudioBuffer<float> block(2, bypassed ? 64 : 0);
	if (bypassed) {
		plugin.processBlockBypassed(block, midi);
		CHECK(block.getMagnitude(0, 64) == 0.0f);
	}
	else {
		plugin.processBlock(block, midi);
	}
	midi.clear();
	run(plugin, audio, midi, 5 * 48000, 64);
	float const last = audio.loudest(audio.audio.size() - 8820);
	if (end == Nothing) {
		CHECK(last > 0.001f); // held, it goes on: the silence below is the key's doing
	}
	else {
		CHECK(last < 0.0001f);
	}
	plugin.releaseResources();
}

TEST_CASE("DeluQ: a key begun twice ends when it is let go of", "[deluq][audio][review]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	auto const [synth, name] = GENERATE(table<std::string, std::string>(
	    {{"MINI", "A01 FAT BASS"}, {"303", "A02 ACID"}, {"M24", "M01 RUBBER BASS"}, {"M24", "M11 PIPES"}, {"FM1-8P", "T17 SOUNDTRACK"}}));
	enum { OneChannel, TwoChannels, Pedal };
	int const way = GENERATE(int(OneChannel), int(TwoChannels), int(Pedal));
	INFO(name << (way == OneChannel ? ", on one channel" : way == TwoChannels ? ", on two channels" : ", with the pedal down"));
	SynthProcessor plugin;
	plugin.deluq().model.choosePreset(presetNamed(synth, name));
	plugin.prepareToPlay(44100.0, 512);
	Played audio;
	juce::MidiBuffer midi;
	int const second = way == TwoChannels ? 2 : 1;
	if (way == Pedal) {
		midi.addEvent(juce::MidiMessage::controllerEvent(1, 64, 127), 0);
	}
	midi.addEvent(on(48), 1);
	run(plugin, audio, midi, 8192, 512);
	midi.addEvent(juce::MidiMessage::noteOn(second, 48, juce::uint8(100)), 0);
	run(plugin, audio, midi, 8192, 512);
	CHECK(audio.loudest() > 0.001f);
	midi.addEvent(juce::MidiMessage::noteOff(1, 48), 0);
	if (second != 1) {
		midi.addEvent(juce::MidiMessage::noteOff(second, 48), 0);
	}
	if (way == Pedal) {
		run(plugin, audio, midi, 8192, 512);
		midi.addEvent(juce::MidiMessage::controllerEvent(1, 64, 0), 0);
	}
	run(plugin, audio, midi, 10 * 44100, 512);
	CHECK(audio.loudest(audio.audio.size() - 8820) < 0.0001f);
	plugin.releaseResources();
}

TEST_CASE("DeluQ: a string of M24's dies away, however long", "[deluq][audio][m24][review]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	SynthProcessor plugin;
	plugin.deluq().model.choosePreset(presetNamed("M24", "M24 STEEL WIRE"));
	plugin.prepareToPlay(44100.0, 512);
	Played audio;
	juce::MidiBuffer midi;
	midi.addEvent(juce::MidiMessage::noteOn(1, 66, juce::uint8(55)), 0); // its loop gained a hair at this pitch: 1 dB more every 13 s
	run(plugin, audio, midi, 4096, 512);
	midi.addEvent(juce::MidiMessage::noteOff(1, 66), 0);
	run(plugin, audio, midi, 20 * 44100, 512);
	size_t const early = audio.audio.size();
	run(plugin, audio, midi, 44100, 512);
	float const before = audio.loudest(early);
	run(plugin, audio, midi, 20 * 44100, 512);
	size_t const late = audio.audio.size();
	run(plugin, audio, midi, 44100, 512);
	CHECK(before > 0);
	CHECK(audio.loudest(late) < 0.5f * before);
	plugin.releaseResources();
}

// ---- DeluQ's engine patch 0067

TEST_CASE("DeluQ: a note of a hosted synth is a hit for the sidechain", "[deluq][audio][review]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	bool const wet = GENERATE(false, true);
	INFO((wet ? "all of it sent to the reverb" : "no reverb"));
	auto const heard = [&](bool cable) {
		std::string sound(presets()[size_t(presetNamed("FM1-8P", "T17 SOUNDTRACK"))].xml);
		auto const put = [&sound](std::string const& old, std::string const& next) {
			REQUIRE(sound.find(old) != std::string::npos);
			sound.replace(sound.find(old), old.size(), next);
		};
		put("polyphonic=", "sideChainSend=\"2147483647\" polyphonic=");
		put("<unison", R"(<sidechain attack="327244" release="936" syncLevel="0" syncType="0" /><unison)");
		if (wet) {
			put(R"(reverbAmount="0x80000000")", R"(reverbAmount="0x7FFFFFFF")");
		}
		if (cable) {
			put("</defaultParams>", R"(<patchCables><patchCable source="compressor" destination="volumePostReverbSend" amount="0x3FFFFFFF" /></patchCables></defaultParams>)");
		}
		SynthProcessor plugin;
		load(plugin, "<delugeVstState version=\"1\" patchName=\"T17\">" + sound.substr(sound.find("<sound")) + "</delugeVstState>");
		plugin.prepareToPlay(44100.0, 64);
		Played audio;
		juce::MidiBuffer midi;
		midi.addEvent(on(57), 0);
		run(plugin, audio, midi, 44100, 64);
		size_t const hit = audio.audio.size();
		midi.addEvent(juce::MidiMessage::noteOn(1, 81, juce::uint8(1)), 0);
		run(plugin, audio, midi, 2048, 64);
		std::vector<float> const before(audio.audio.begin() + long(hit) - 4096, audio.audio.begin() + long(hit));
		std::vector<float> const after(audio.audio.begin() + long(hit) + 1024, audio.audio.end()); // past the latency and the attack
		plugin.releaseResources();
		return std::pair(Played{before}.loudest(), Played{after}.loudest());
	};
	auto const [before, after] = heard(true);
	auto const [plainBefore, plainAfter] = heard(false);
	CHECK(plainAfter > 0.01f);
	CHECK(before > 0.9f * plainBefore); // the first note's dip is over
	CHECK(after < 0.1f * plainAfter);
}
