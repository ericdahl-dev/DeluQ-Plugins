// Plays a plain sound of the Deluge's own with its renders cut where the board's are and not where the plugin's are, to show whether that is
// all there is between the two: a voice's levels go in steps of a render. Notes and tempo as for tests/trial_host.
//   cuts <preset> <notes> <raw file> [<the board's raw file>]      at 44.1 kHz and PT_BPM, or 120
// With the board's: looks for how many random numbers the board drew before its first note, as a song draws some while it is loaded.
// The board ends a render at each tick of its timer and at each note's start and end, and goes on from there in renders of 64
// (audio_engine.cpp: tickSongFinalizeWindows() and getRenderSize(), with the offline codec's room of 32). The plugin's end at the multiples of
// 64 samples and at each note's.
#include "plugins/deluq/board/Playing.h"
#include "util/functions.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>

namespace {
std::string read(char const* path) {
	std::ifstream file(path, std::ios::binary);
	return {std::istreambuf_iterator<char>(file), {}};
}
struct Event {
	int64_t at;
	bool on;
	int note, velocity;
};
std::vector<StereoSample> play(std::string const& text, std::vector<Event> const& events, double beats, double perTick, int draws, size_t length) {
	std::vector<StereoSample> out(length);
	deluq::board::Refusal why;
	std::string missing;
	auto const playing = deluq::board::Playing::read(text, true, why, missing);
	if (playing == nullptr) {
		return {};
	}
	deluq::board::Playing::Use const use(*playing);
	for (int i = 0; i < draws; i++) {
		(void)getNoise();
	}
	playing->tempo(beats);
	size_t next = 0;
	int64_t ticks = 0;
	for (int64_t at = 0, end = int64_t(length); at < end;) {
		for (; next < events.size() && events[next].at <= at; next++) {
			auto const& event = events[next];
			event.on ? playing->noteOn(event.note, event.velocity) : playing->noteOff(event.note);
		}
		auto const tickAt = [&] { return int64_t(double(ticks) * perTick); };
		while (tickAt() <= at) {
			ticks++;
		}
		int64_t const to = std::min({at + 64, tickAt(), next < events.size() ? events[next].at : end, end});
		playing->render(std::span(out).subspan(size_t(at), size_t(to - at)));
		at = to;
	}
	for (auto& sample : out) {
		sample = {deluq::board::loud(sample.l) & ~255, deluq::board::loud(sample.r) & ~255}; // the board's file has 24 bits
	}
	return out;
}
} // namespace

int main(int count, char** arguments) {
	if (count < 4) {
		return 2;
	}
	std::string const text = read(arguments[1]), board = count > 4 ? read(arguments[4]) : "";
	std::ifstream notes(arguments[2]);
	std::vector<Event> events;
	char const* const bpm = std::getenv("PT_BPM");
	double const beats = bpm != nullptr ? std::atof(bpm) : 120, perTick = 44100 * 60 / beats / 96;
	double tick, length;
	for (int note, velocity; notes >> tick >> length >> note >> velocity;) {
		events.push_back({std::llround(tick * perTick), true, note, velocity});
		events.push_back({std::llround((tick + length) * perTick), false, note, 0});
	}
	std::ranges::stable_sort(events, [](Event const& x, Event const& y) { return x.at != y.at ? x.at < y.at : !x.on && y.on; });
	int draws = 0;
	constexpr size_t kSome = 2000;
	while (board.size() > kSome * sizeof(StereoSample) && draws < 5000
	       && std::memcmp(play(text, events, beats, perTick, draws, kSome).data(), board.data(), kSome * sizeof(StereoSample)) != 0) {
		draws++;
	}
	auto const out = play(text, events, beats, perTick, draws, size_t(5.1 * 44100));
	std::ofstream(arguments[3], std::ios::binary).write(reinterpret_cast<char const*>(out.data()), std::streamsize(out.size() * sizeof(StereoSample)));
	std::puts(("latency 0 samples, " + std::to_string(draws) + " random numbers drawn first").c_str());
	return out.empty() ? 1 : 0;
}
