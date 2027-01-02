// How long the engine behind DeluqEngine.h takes for a block of 64 frames at 44.1 kHz, which both engines render in one go: each build makes
// this program with its own (compare_time.sh). One line for each preset of the 303, in microseconds: its name, the median, the mean,
// the longest but for one in a thousand, and the longest. A note is always held, every second one is accented, and some slide.
#include "plugins/deluq/DeluqEngine.h"
#include "plugins/deluq/DeluqPresetList.h"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <numeric>

namespace {
struct Untouched final : deluq::Controls {
	Control control(int) const override { return {}; } // for no sound: each knob stays as the preset has it
	deluq::Positions positions() const override { return {}; }
	bool changed() const override { return false; }
	bool turned() const override { return false; }
};
constexpr int kFrames = 64, kWarm = 1000, kBlocks = 30000, kStep = 90;
} // namespace

int main() {
	for (auto const& preset : deluq::presets()) {
		if (preset.synth != "303") {
			continue;
		}
		Untouched const knobs;
		auto const engine = deluq::makeEngine(knobs);
		if (engine->load(preset.xml, {}, preset.name, false, [](deluq::Loaded const&) {}) != deluq::Read::Ok) {
			std::fprintf(stderr, "%s is refused\n", preset.name.c_str());
			return 1;
		}
		engine->prepare(44100, kFrames);
		float left[kFrames], right[kFrames], loudest = 0;
		std::vector<double> times;
		for (int i = 0; i < kBlocks; i++) {
			if (i % kStep == 0) {
				int const note = 30 + i / kStep * 7 % 24, last = 30 + (i / kStep - 1) * 7 % 24;
				uint8_t const on[] = {0x90, uint8_t(note), uint8_t(i / kStep % 2 == 0 ? 127 : 70)}, off[] = {0x80, uint8_t(last), 0};
				engine->midi(0, on, 3);
				if (i > 0) {
					engine->midi(20, off, 3);
				}
			}
			auto const before = std::chrono::steady_clock::now();
			engine->render(left, right, kFrames);
			times.push_back(std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - before).count());
			loudest = std::max(loudest, *std::ranges::max_element(left));
		}
		if (loudest < 0.01f) {
			std::fprintf(stderr, "%s is silent\n", preset.name.c_str());
			return 1;
		}
		times.erase(times.begin(), times.begin() + kWarm);
		std::ranges::sort(times);
		std::string name = preset.name;
		std::ranges::replace(name, ' ', '_');
		std::printf("%s %.3f %.3f %.3f %.3f\n", name.c_str(), times[times.size() / 2],
		            std::accumulate(times.begin(), times.end(), 0.) / double(times.size()), times[times.size() * 999 / 1000], times.back());
	}
}
