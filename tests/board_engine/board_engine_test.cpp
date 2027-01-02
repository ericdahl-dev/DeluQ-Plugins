// The board's engine as the shell drives it (plugins/deluq/board), without a host: what the audio thread may not do, copies side by side,
// what is refused, and a plain sound's settings. That it sounds as the board does is tests/board/same.py's to say. Exit 1 if something is
// wrong.
//   board_engine_test [<tests/board/saved.preset>]   holds the preset that is saved here to that file, which the board plays
#include "engine/host_shim/memory_shim.h"
#include "plugins/deluq/DeluqEngine.h"
#include "plugins/deluq/DeluqPresetList.h"
#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <thread>

namespace {
using namespace deluq;
int wrong = 0;
void check(bool right, std::string const& what) {
	std::printf("%s %s\n", right ? "ok   " : "WRONG", what.c_str());
	wrong += right ? 0 : 1;
}

struct Knobs final : Controls {
	uint32_t sound = 0;
	std::array<std::atomic<float>, kKnobs> values{};
	std::array<std::atomic<bool>, kKnobs> set{};
	Control control(int knob) const override { return {values[size_t(knob)], set[size_t(knob)], sound}; }
	Positions positions() const override {
		Positions all;
		for (int i = 0; i < kKnobs; i++) {
			all[size_t(i)] = set[size_t(i)] ? positionOf(values[size_t(i)]) : kUnset;
		}
		return all;
	}
	bool changed() const override { return false; }
	bool turned() const override { return false; }
};
struct Player {
	Knobs knobs;
	std::unique_ptr<Engine> engine = makeEngine(knobs);
	std::vector<float> left, right;

	Read load(std::string_view xml) {
		return engine->load(xml, {}, "x", false, [this](Loaded const& loaded) { knobs.sound = loaded.sound; });
	}
	void send(int at, uint8_t status, int note, int value) {
		uint8_t const bytes[3] = {status, uint8_t(note), uint8_t(value)};
		engine->midi(at, bytes, 3);
	}
	/// Notes that slide, are accented, end early and come in the middle of a block. No memory is taken or given back
	void play(int blocks, int frames, int seed) {
		left.reserve(left.size() + size_t(blocks * frames));
		right.reserve(left.capacity());
		std::vector<float> l(size_t(frames), 0.f), r(size_t(frames), 0.f);
		int last = 0;
		for (int i = 0; i < blocks; i++) {
			{
				deluge::vst::RtAllocGuard const guard;
				if (i % 9 == 0) {
					int const note = 30 + (i * 7 + seed * 5) % 24;
					send(i % frames, 0x90, note, i % 2 == 0 ? 127 : 70);
					if (last != 0) {
						send(std::min(frames - 1, i % frames + 40), 0x80, last, 0);
					}
					last = note;
				}
				if (i % 50 == 20) {
					send(0, 0xE0, 0, i % 100);
					send(1, 0xB0, 64, i % 100 == 20 ? 127 : 0);
				}
				if (i % 200 == 199) {
					send(3, 0xB0, i % 400 == 199 ? 123 : 120, 0);
				}
				engine->render(l.data(), r.data(), frames);
			}
			left.insert(left.end(), l.begin(), l.end());
			right.insert(right.end(), r.begin(), r.end());
		}
	}
	float peak() const {
		float most = 0;
		for (float const sample : left) {
			most = std::max(most, std::abs(sample));
		}
		return most;
	}
};
std::vector<std::string_view> ofThe303() {
	std::vector<std::string_view> some;
	for (auto const& preset : presets()) {
		if (preset.synth == "303") {
			some.push_back(preset.xml);
		}
	}
	return some;
}
std::vector<float> alone(std::string_view xml, int seed) {
	Player player;
	player.load(xml);
	player.engine->prepare(44100, 512);
	player.play(600, 256, seed);
	return player.left;
}

void noMemoryOnTheAudioThread() {
	auto const sounds = ofThe303();
	// That it sees what is taken here, in the C++ library, which is a file of its own, and in the engine
	auto const seen = [](auto const& take) {
		deluge::vst::resetRtAllocViolationCounts();
		deluge::vst::RtAllocGuard const guard;
		take();
		return deluge::vst::getRtAllocViolationCount();
	};
	uint64_t const here = seen([] { ::operator delete(::operator new(1)); }), library = seen([] { std::string().append(1000, 'x'); }),
	               engine = seen([&] { Player().load(sounds[0]); });
	bool const sees = deluge::vst::hasGlobalNewRtTrap();
	check(!sees || (here == 1 && library > 0 && engine > 10),
	      "the trap sees memory taken here " + std::to_string(here) + " times, in the C++ library " + std::to_string(library) + ", by a load "
	          + std::to_string(engine) + (sees ? "" : " (none in this build: a sanitizer has the allocator)"));
	deluge::vst::resetRtAllocViolationCounts();
	float least = 1;
	for (double const rate : {44100., 48000., 96000.}) {
		Player player;
		player.engine->prepare(rate, 512);
		for (size_t i = 0; i < sounds.size() * 2; i++) { // the next comes while the last sounds, and the audio thread changes them
			player.load(sounds[i % sounds.size()]);
			player.left.clear();
			player.right.clear();
			player.play(300, int(64 + i * 31), int(i));
			for (int knob = 0; knob < kKnobs; knob++) {
				player.knobs.values[size_t(knob)] = float(i % 5) / 4;
				player.knobs.set[size_t(knob)] = i % 2 == 0;
			}
			if (player.peak() < 0.01f) {
				std::printf("      silent: preset %zu at %.0f Hz, the change %zu, peak %f\n", i % sounds.size(), rate, i, player.peak());
			}
			least = std::min(least, player.peak());
		}
		player.engine->release();
	}
	check(least > 0.01f, "each sounds after a change: the quietest peaks at " + std::to_string(least));
	auto const taken = deluge::vst::getRtAllocViolationCount(), given = deluge::vst::getRtDeallocViolationCount();
	check(!sees || taken + given == 0, "the audio thread took memory " + std::to_string(taken) + " times and gave back " + std::to_string(given)
	                                       + (sees ? "" : " (not seen in this build: a sanitizer has the allocator)"));
}

// Each on a thread of its own, all at once, several times: the bytes it plays alone. And loaded at once, which makes the shared table
void copiesAtOnce() {
	auto const sounds = ofThe303();
	std::vector<std::vector<float>> together(16);
	std::vector<std::thread> threads;
	for (size_t i = 0; i < together.size(); i++) {
		threads.emplace_back([&, i] { together[i] = alone(sounds[i % sounds.size()], int(i)); });
	}
	for (auto& thread : threads) {
		thread.join();
	}
	int same = 0;
	for (size_t i = 0; i < together.size(); i++) {
		bool const sounding = !together[i].empty() && std::ranges::max(together[i]) > 0.01f; // silence is the same too
		same += sounding && together[i] == alone(sounds[i % sounds.size()], int(i)) ? 1 : 0;
	}
	check(same == int(together.size()), std::to_string(same) + " of " + std::to_string(together.size()) + " copies at once play what each plays alone");
}

/// As tests/board/around.py has it: a saw, all open
constexpr std::string_view kPlain = R"(<?xml version="1.0" encoding="UTF-8"?>
<sound firmwareVersion="c1.4.0" earliestCompatibleFirmware="4.1.0-alpha" polyphonic="poly" voicePriority="1" mode="subtractive"
	lpfMode="24dB" modFXType="none">
	<osc1 type="saw" transpose="0" cents="0" retrigPhase="0" />
	<osc2 type="square" transpose="0" cents="0" retrigPhase="0" />
	<unison num="1" detune="8" />
	<defaultParams portamento="0x80000000" oscAVolume="0x7FFFFFFF" oscBVolume="0x80000000" noiseVolume="0x80000000" volume="0x4CCCCCA8"
		pan="0x00000000" lpfFrequency="0x7FFFFFFF" lpfResonance="0x80000000" hpfFrequency="0x80000000" hpfResonance="0x80000000">
		<envelope1 attack="0x80000000" decay="0xE6666654" sustain="0x7FFFFFFF" release="0x80000000" />
	</defaultParams>
</sound>
)";
std::string with(std::string_view text, std::string_view old, std::string_view now) {
	std::string changed(text);
	size_t const at = changed.find(old);
	if (at == changed.npos) {
		check(false, "the text has " + std::string(old));
	}
	return at == changed.npos ? changed : changed.replace(at, old.size(), now);
}
struct PlainPlayer : Player {
	PlainPlayer() { engine->takeDelugeSounds(); }
};

void plainSounds() {
	PlainPlayer player;
	player.engine->prepare(44100, 512);
	auto const plays = [&](std::string_view text, std::string const& what) {
		player.left.clear();
		player.right.clear();
		bool const read = player.load(text) == Read::Ok;
		deluge::vst::resetRtAllocViolationCounts();
		player.play(300, 100, 1);
		check(read && player.peak() > 0.01f && deluge::vst::getRtAllocViolationCount() + deluge::vst::getRtDeallocViolationCount() == 0,
		      what + " plays, and the audio thread takes no memory; peak " + std::to_string(player.peak()) + " " + player.engine->lastError());
	};
	plays(kPlain, "a plain saw");
	for (std::string_view const wave : {"square", "sine", "triangle"}) {
		plays(with(kPlain, "type=\"saw\"", "type=\"" + std::string(wave) + "\""), "a plain " + std::string(wave));
	}
	plays(with(with(kPlain, "oscBVolume=\"0x80000000\"", "oscBVolume=\"0x7FFFFFFF\""), "noiseVolume=\"0x80000000\"", "noiseVolume=\"0x20000000\""),
	      "both oscillators and noise");
	plays(with(kPlain, "num=\"1\"", "num=\"8\""), "a unison of eight");
	plays(with(kPlain, "c1.4.0", "4.1.3"), "one from the official firmware");
	plays(with(kPlain, "</defaultParams>",
	           "<patchCables><patchCable source=\"velocity\" destination=\"volume\" amount=\"0x3FFFFFE8\" />"
	           "<patchCable source=\"lfo1\" destination=\"lpfFrequency\" amount=\"0x20000000\" /></patchCables></defaultParams>"),
	      "one with cables");
	plays(with(with(kPlain, "24dB", "12dB"), "lpfFrequency=\"0x7FFFFFFF\"", "lpfFrequency=\"0x08000000\""), "one through the ladder");

	auto const refused = [&](std::string const& text, std::string const& what, std::string_view word) {
		bool const right = player.load(text) == Read::NotOurs && player.engine->lastError().find(word) != std::string::npos;
		check(right, what + " is refused: " + player.engine->lastError());
	};
	for (std::string const type : {"sample", "wavetable", "dx7", "supersaw", "analogSaw", "analogSquare", "inLeft", "inStereo", "nonsense"}) {
		refused(with(kPlain, "type=\"saw\"", "type=\"" + type + "\""), type, "type");
		refused(with(kPlain, "<osc1 type=\"saw\" transpose=\"0\" cents=\"0\" retrigPhase=\"0\" />", "<osc1><type>" + type + "</type></osc1>"),
		        type + " as a tag", "type");
	}
	for (std::string const mode : {"fm", "ringmod"}) {
		refused(with(kPlain, "subtractive", mode), mode, "mode");
	}
	for (std::string const effect : {"grainFX", "trio"}) {
		refused(with(kPlain, "modFXType=\"none\"", "modFXType=\"" + effect + "\""), effect, "modFXType");
	}
	for (std::string const tag : {"<midiKnobs><midiKnob channel=\"0\" ccNumber=\"3\" /></midiKnobs>", "<ringMod>1</ringMod>", "<fx><type>grainFX</type></fx>",
	                              "<modulator1 transpose=\"0\" />", "<midiOutput channel=\"1\" />", "<osc1 fileName=\"SAMPLES/a.wav\" />",
	                              "<osc1><sampleRanges /></osc1>", "<osc1 dx7patch=\"00\" />", "<fileName>SAMPLES/a.wav</fileName>"}) {
		refused(with(kPlain, "<unison", tag + "<unison"), tag, "hasn't");
	}
	int taken = 0;
	for (size_t length = 0; length + 2 < kPlain.size(); length++) { // no end of it may hang, crash or pass for a whole one
		taken += player.load(kPlain.substr(0, length)) == Read::Damaged ? 0 : 1;
	}
	check(taken == 0, std::to_string(taken) + " of the cut-off texts weren't seen as damaged");
	plays(kPlain, "the plain saw after those");
	plays(ofThe303()[1], "a 303 after it");
}

enum { kMode, kFrequency, kResonance, kAttack, kDecay, kSustain, kRelease, kVolume, kAll };
constexpr char const* kIds[kAll] = {"lpfMode",   "lpfFrequency", "lpfResonance", "env1Attack",
                                    "env1Decay", "env1Sustain",  "env1Release",  "volumePostFX"};
// Another value for each than kPlain has, all to be heard
constexpr std::array<int32_t, kAll> kTurned = {4, 0x08000000, 0x10000000, -0x30000000, -0x10000000, 0x10000000, -0x20000000, 0x30000000};

/// A set and a played sound, the same from one call to the next
std::vector<float> played(Player& player) {
	player.left.clear();
	player.right.clear();
	player.play(400, 200, 3);
	return player.left;
}
std::unique_ptr<PlainPlayer> with(std::string_view text, bool turned) {
	auto player = std::make_unique<PlainPlayer>();
	player->engine->prepare(44100, 512);
	player->load(text);
	for (int i = 0; turned && i < kAll; i++) {
		player->engine->set(i, kTurned[size_t(i)]);
	}
	return player;
}
bool has(Engine const& engine, std::array<int32_t, kAll> const& values) {
	for (int i = 0; i < kAll; i++) {
		if (engine.setting(i) != values[size_t(i)]) {
			return false;
		}
	}
	return true;
}
constexpr std::array<int32_t, kAll> kOfPlain = {1,           0x7FFFFFFF, INT32_MIN, INT32_MIN, int32_t(0xE6666654),
                                                0x7FFFFFFF, INT32_MIN,  0x4CCCCCA8};

void settings() {
	auto const player = with(kPlain, false);
	auto& engine = *player->engine;
	auto const table = engine.settings();
	bool named = table.size() == kAll;
	for (size_t i = 0; named && i < kAll; i++) {
		named = table[i].id == kIds[i] && (i == kMode ? table[i].choices == 7 : table[i].choices == 0);
	}
	check(named, "there are eight settings, with the names of the Deluge's files");
	check(has(engine, kOfPlain), "each says what the file has");
	check(engine.settingText(kFrequency, 0x7FFFFFFF) == "50" && engine.settingText(kFrequency, INT32_MIN) == "0" && engine.settingText(kVolume, 0) == "25"
	          && engine.settingText(kMode, 1) == "24dB" && engine.settingText(kMode, 4) == "SVF_Band" && engine.settingText(kMode, 6) == "Off",
	      "they read as on the Deluge");
	check(Player().engine->settings().empty(), "DeluQ itself has none of them");

	// Each while notes sound: it is heard, no other setting moves, and the audio thread takes no memory (play() has the trap)
	deluge::vst::resetRtAllocViolationCounts();
	for (int i = 0; i < kAll; i++) {
		// Some are only heard where another isn't at its end
		int const other = i == kMode || i == kResonance ? kFrequency : i == kDecay ? kSustain : i;
		int32_t const others = other == i ? kOfPlain[size_t(i)] : -0x20000000;
		auto const plays = [&](int value, bool turn) {
			auto one = with(kPlain, false);
			one->engine->set(other, others);
			one->play(100, 200, 3);
			if (turn) {
				deluge::vst::RtAllocGuard const guard; // a turn takes none either
				one->engine->set(i, value);
			}
			one->play(300, 200, 3);
			return one;
		};
		auto const before = plays(0, false);
		for (int choice = 0; choice < (i == kMode ? 7 : 1); choice++) {
			int32_t const value = i == kMode ? choice : kTurned[size_t(i)];
			auto const one = plays(value, true);
			auto expected = kOfPlain;
			expected[size_t(other)] = others;
			expected[size_t(i)] = value;
			bool const heard = one->left != before->left;
			check(heard == (value != kOfPlain[size_t(i)]) && one->peak() < 8 && has(*one->engine, expected),
			      std::string(kIds[i]) + " to " + engine.settingText(i, value) + " while notes sound; peak " + std::to_string(one->peak()));
		}
	}
	check(deluge::vst::getRtAllocViolationCount() + deluge::vst::getRtDeallocViolationCount() == 0, "no turn took memory");

	{ // two turns between two blocks
		auto const one = with(kPlain, false), two = with(kPlain, false), none = with(kPlain, false);
		for (auto* const each : {one.get(), two.get(), none.get()}) {
			each->play(100, 200, 3);
		}
		one->engine->set(kVolume, 0);
		two->engine->set(kVolume, INT32_MIN);
		two->engine->set(kVolume, 0);
		one->play(300, 200, 3);
		two->play(300, 200, 3);
		none->play(300, 200, 3);
		check(one->left == two->left && one->left != none->left, "of two turns between two blocks the last one counts");
	}
	std::string const turned = with(kPlain, true)->engine->preset();
	{ // turned while it waits for the sound before it to fade
		auto const one = with(kPlain, false), two = with(kPlain, false);
		for (auto* const each : {one.get(), two.get()}) {
			each->send(0, 0x90, 40, 100);
			each->play(1, 200, 3);
		}
		auto const number = one->engine->settingsVersion();
		one->load(kPlain);
		for (int i = 0; i < kAll; i++) {
			one->engine->set(i, kTurned[size_t(i)]);
		}
		two->load(turned);
		check(one->engine->settingsVersion() != number, "a load has another number");
		auto const first = played(*one);
		check(first == played(*two) && one->peak() > 0.01f, "turns right after a load are the new sound's, while it waits for the old one to fade");
	}
	{
		Player other;
		auto const acid = ofThe303()[1];
		other.engine->takeDelugeSounds();
		other.load(acid);
		other.engine->set(kVolume, 0);
		check(other.engine->setting(kVolume) == 0 && other.engine->setting(-1) == 0, "a 303 has none of these settings");
	}
}

/// A second thread turns, loads and saves without a pause while the sound plays: for the thread sanitizer, and that it ends
void turnedAndSavedWhilePlaying() {
	auto const player = with(kPlain, false);
	std::atomic<bool> done = false;
	std::atomic<int> saved = 0, wrongly = 0;
	std::thread hand([&] {
		for (int i = 0; !done; i++) {
			player->engine->set(i % kAll, i % kAll == kMode ? i / kAll % 7 : i * 0x01234567);
			if (i % 400 == 0) {
				saved++;
				wrongly += player->engine->preset().empty() ? 1 : 0;
			}
			if (i % 1600 == 0) {
				player->load(kPlain);
			}
		}
	});
	player->play(3000, 128, 5);
	done = true;
	hand.join();
	check(saved > 0 && wrongly == 0 && player->peak() > 0.01f, "turned, loaded and saved " + std::to_string(saved) + " times while it plays");
}

void saving(char const* reference) {
	auto const turned = with(kPlain, true);
	std::string const text = turned->engine->preset();
	auto const again = with(text, false);
	check(has(*again->engine, kTurned) && again->engine->lastError().empty(), "a saved sound has the settings it was turned to " + again->engine->lastError());
	check(again->engine->preset() == text && !text.empty(), "saved again it is the same text, of " + std::to_string(text.size()) + " characters");
	auto const live = played(*turned);
	check(live == played(*again) && turned->peak() > 0.01f, "it plays what the turned one plays");
	check(live != played(*with(kPlain, false)), "which isn't what it was");

	juce::MemoryBlock state;
	turned->engine->save(state, {});
	std::string opened;
	Assets assets;
	check(turned->engine->open(state.getData(), int(state.getSize()), opened, assets) && opened == text, "a set holds the same text, after it played too");
	{
		auto const one = with(kPlain, true), two = with(kPlain, true);
		for (int i = 0; i < 20; i++) {
			one->play(10, 200, i);
			two->play(10, 200, i);
			(void)one->engine->preset();
		}
		check(one->left == two->left, "saving changes nothing in what plays");
	}
	if (reference != nullptr) {
		std::ifstream in(reference, std::ios::binary);
		bool const same = std::string(std::istreambuf_iterator<char>(in), {}) == text;
		if (!same) {
			std::ofstream("saved.preset", std::ios::binary) << text;
		}
		check(same, "the text is the one that the board plays; otherwise it is in saved.preset now");
	}

	// The six synths come with it
	int same = 0;
	auto const all = presets();
	for (auto const& preset : all) {
		Player one, two, three;
		one.load(preset.xml);
		for (size_t i = 0; i < kKnobs; i += 3) {
			one.knobs.values[i] = 0.3f;
			one.knobs.set[i] = true;
		}
		three.load(rewritten(preset.xml));
		two.load(one.engine->preset());
		two.knobs.sound = 0; // another sound's, so that it plays with what the text has for them
		Player bare;
		bare.load(preset.xml);
		for (Player* const each : {&one, &two, &three, &bare}) {
			each->engine->prepare(44100, 512);
			each->play(60, 200, 3);
		}
		bool const right = one.left == two.left && three.left == bare.left;
		if (!right) {
			std::printf("      %s %s: with knobs %s, without %s\n", std::string(preset.synth).c_str(), std::string(preset.name).c_str(),
			            one.left == two.left ? "same" : "other", three.left == bare.left ? "same" : "other");
		}
		same += right ? 1 : 0;
	}
	check(same == int(all.size()), std::to_string(same) + " of " + std::to_string(all.size()) + " of DeluQ's presets play the same once saved, with knobs turned and without");
}

void whatIsRefused() {
	Player player;
	auto const acid = ofThe303()[1];
	check(player.load("<sound firmwareVersion=\"c1.4.0\" mode=\"subtractive\"><osc1 type=\"saw\" /><defaultParams volume=\"0x4CCCCCA8\" /></sound>")
	          == Read::NotOurs,
	      "a sound of the Deluge's own synths is refused by its kind");
	check(player.load("") == Read::Damaged && player.load("<kit></kit>") == Read::Damaged && player.load("no preset") == Read::Damaged,
	      "what is no preset is refused");
	for (std::string_view const effect : {"grainFX", "trio"}) {
		std::string with(acid);
		with.replace(with.find("modFXType=\"none\""), 16, "modFXType=\"" + std::string(effect) + "\"");
		check(player.load(with) == Read::Damaged && player.engine->lastError().find("effect") != std::string::npos,
		      "a 303 with the effect " + std::string(effect) + " is refused, and it says why");
	}
	for (size_t length = 0; length < acid.size(); length += 13) { // no end of it may hang or crash
		player.load(acid.substr(0, length));
	}
	check(player.load(acid) == Read::Ok, "a preset is read after those");
	check(rewritten("no preset").empty(), "nothing is written for what is no preset");
}
} // namespace

int main(int count, char** arguments) {
	copiesAtOnce(); // first: nothing has made the shared table yet
	noMemoryOnTheAudioThread();
	whatIsRefused();
	plainSounds();
	settings();
	saving(count > 1 ? arguments[1] : nullptr);
	turnedAndSavedWhilePlaying();
	return wrong > 0 ? 1 : 0;
}
