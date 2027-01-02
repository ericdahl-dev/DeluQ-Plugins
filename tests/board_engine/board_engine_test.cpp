// The board's engine as the shell drives it (plugins/deluq/board), without a host: what the audio thread may not do, copies side by side,
// and what is refused. That it sounds as the board does is tests/board/same.py's to say.
//   board_engine_test             all of it; exit 1 if something is wrong
//   board_engine_test time        how long the 303 takes (see time())
#include "engine/host_shim/memory_shim.h"
#include "plugins/deluq/DeluqEngine.h"
#include "plugins/deluq/DeluqPresetList.h"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstring>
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
	Positions positions() const override { return {}; }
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
	{ // that it sees one
		deluge::vst::resetRtAllocViolationCounts();
		deluge::vst::RtAllocGuard const guard;
		::operator delete(::operator new(1));
	}
	bool const sees = deluge::vst::getRtAllocViolationCount() > 0;
	deluge::vst::resetRtAllocViolationCounts();
	auto const sounds = ofThe303();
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
		same += together[i] == alone(sounds[i % sounds.size()], int(i)) ? 1 : 0;
	}
	check(same == int(together.size()), std::to_string(same) + " of " + std::to_string(together.size()) + " copies at once play what each plays alone");
}

void whatIsRefused() {
	Player player;
	auto const acid = ofThe303()[1];
	check(player.load("<sound firmwareVersion=\"c1.4.0\" mode=\"subtractive\"><osc1 type=\"saw\" /><defaultParams volume=\"0x4CCCCCA8\" /></sound>")
	          == Read::NotOurs,
	      "a sound of the Deluge's own synths is refused by its kind");
	check(player.load("") == Read::Damaged && player.load("<kit></kit>") == Read::Damaged && player.load("no preset") == Read::Damaged,
	      "what is no preset is refused");
	for (size_t length = 0; length < acid.size(); length += 13) { // no end of it may hang or crash
		player.load(acid.substr(0, length));
	}
	check(player.load(acid) == Read::Ok, "a preset is read after those");
	check(player.engine->preset().empty() && rewritten(acid).empty(), "this build writes no preset, and gives nothing in its place");
}

/// The time of a block of 64 frames, over the 303's presets with a note always held: the median, the longest and the sum, in microseconds.
/// The same code times the other engine (see .github/workflows/board-engine.yml).
void time() {
	for (auto const xml : ofThe303()) {
		Player player;
		player.load(xml);
		player.engine->prepare(44100, 64);
		std::vector<float> l(64), r(64);
		std::vector<double> times;
		for (int i = 0; i < 30000; i++) {
			if (i % 90 == 0) {
				player.send(0, 0x90, 30 + i / 90 % 24, i % 180 == 0 ? 127 : 70);
				if (i > 0) {
					player.send(20, 0x80, 30 + (i / 90 - 1) % 24, 0);
				}
			}
			auto const before = std::chrono::steady_clock::now();
			player.engine->render(l.data(), r.data(), 64);
			times.push_back(std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - before).count());
		}
		times.erase(times.begin(), times.begin() + 1000);
		double sum = 0;
		for (double const one : times) {
			sum += one;
		}
		std::ranges::sort(times);
		std::printf("%.3f %.3f %.3f %.3f\n", times[times.size() / 2], sum / double(times.size()), times[times.size() * 999 / 1000], times.back());
	}
}
} // namespace

int main(int count, char** arguments) {
	if (count > 1 && std::strcmp(arguments[1], "time") == 0) {
		time();
		return 0;
	}
	copiesAtOnce(); // first: nothing has made the shared table yet
	noMemoryOnTheAudioThread();
	whatIsRefused();
	return wrong > 0 ? 1 : 0;
}
