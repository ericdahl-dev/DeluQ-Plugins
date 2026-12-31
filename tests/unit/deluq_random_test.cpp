// A long, wild session, the same for the same seed: the window's hand, the host's automation and notes with the pedal on an audio thread,
// saves on a third, audio that stops and starts at other rates and block sizes. In the end nothing sounds, a saved state opens to the same
// sound, and the audio thread took no memory. DELUQ_RANDOM_STEPS and DELUQ_RANDOM_SEED make it longer or another.
#include "DeluqEditor.h"
#include "deluq_test_tools.h"
#include "host_shim/memory_shim.h"
#include "host_shim/xml_memory_io.h"
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <mutex>
#include <random>
#include <sstream>
#include <thread>

using namespace deluq_test;
using namespace deluq;
using ButtonKind = FrameButton::Kind;

namespace deluge::vst {
struct DeluqTests {
	/// The audio thread's own sound as a preset, while there is no audio thread.
	static std::string playing(SynthProcessor& plugin) {
		ScopedEngineContext const scope(*plugin.ctx_);
		return MemoryXMLSerializer::serializeSoundPatch(*plugin.sound_, plugin.paramManager_, *plugin.ctx_);
	}
};
} // namespace deluge::vst

namespace {
std::string soundIn(std::string const& state) {
	std::string const end = "</sound>";
	size_t const from = state.find("<sound"), to = state.find(end);
	return "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n" + state.substr(from, to + end.size() - from) + "\n";
}
/// The lines that aren't the same, but for how many voices the synth has: M24 says that of the model that plays, a file of its record's, and
/// nothing that reads it goes by it.
std::string differences(std::string const& saved, std::string const& plays) {
	std::istringstream one(saved), other(plays);
	std::string all, a, b;
	while (true) {
		bool const more = bool(std::getline(one, a)), too = bool(std::getline(other, b));
		if (!more && !too) {
			return all;
		}
		if (!more || !too || (a != b && !a.contains("hostedVoices="))) {
			all += "saved " + (more ? a : "nothing") + ", plays " + (too ? b : "nothing") + "\n";
		}
		a.clear();
		b.clear();
	}
}
int fromEnvironment(char const* name, int otherwise) {
	char const* const text = std::getenv(name);
	return text != nullptr ? std::atoi(text) : otherwise;
}
struct Dice {
	std::mt19937 engine;
	int operator()(int below) { return int(engine() % uint32_t(below)); }
	float place() { return float((*this)(1001)) / 1000; }
};

/// The host's audio: blocks one after another until it is told to stop, on a thread of its own.
class Audio {
public:
	Audio(SynthProcessor& plugin, uint32_t seed) : plugin_(plugin), dice_{std::mt19937(seed)} {}
	void start(double rate, int frames) {
		plugin_.prepareToPlay(rate, frames);
		frames_ = frames;
		rate_ = rate;
		stop_ = false;
		thread_ = std::thread([this] { run(); });
	}
	void stop() {
		stop_ = true;
		thread_.join();
		plugin_.releaseResources();
		// Whoever holds a key lets go of it while there is no audio: the plugin never hears of that
		down_ = {};
		pedal_ = {};
	}
	/// Ends each note as a player would, one release for a key however often it was begun, and gives the peak of each second after that.
	std::vector<float> tail(int seconds) {
		juce::AudioBuffer<float> audio(2, frames_);
		juce::MidiBuffer midi;
		for (int channel = 0; channel < 16; channel++) {
			for (int note = 0; note < 128; note++) {
				if (down_[size_t(channel)][size_t(note)]) {
					midi.addEvent(juce::MidiMessage::noteOff(channel + 1, note), 0);
				}
			}
			if (pedal_[size_t(channel)]) {
				midi.addEvent(juce::MidiMessage::controllerEvent(channel + 1, 64, 0), 1);
			}
			midi.addEvent(juce::MidiMessage::pitchWheel(channel + 1, 8192), 0);
		}
		std::vector<float> peaks(static_cast<size_t>(seconds));
		for (double at = 0; at < seconds; at += frames_ / rate_) {
			audio.clear();
			plugin_.processBlock(audio, midi);
			midi.clear();
			float& peak = peaks[size_t(at)];
			peak = std::max(peak, audio.getMagnitude(0, frames_));
		}
		return peaks;
	}
	void finish() {
		stop_ = true;
		thread_.join();
	}
	std::atomic<int> blocks{0};

private:
	void run() {
		juce::AudioBuffer<float> audio(2, 4096);
		juce::MidiBuffer midi;
		midi.ensureSize(65536);
		while (!stop_) {
			midi.clear();
			int const frames = dice_(4) == 0 ? 1 + dice_(frames_) : frames_; // a host may give less than it said
			for (int i = dice_(2048) < std::max(2 * frames, 64) ? dice_(8) : 0; i > 0; i--) { // a player's flood, in small blocks too
				int const channel = dice_(8) == 0 ? dice_(16) : 0, at = dice_(frames);
				int const note = dice_(4) == 0 ? newest_ : 30 + dice_(60); // often the newest key again, held or not, on this channel or another
				switch (dice_(6)) {
				case 0:
				case 1:
					midi.addEvent(juce::MidiMessage::noteOn(channel + 1, note, juce::uint8(1 + dice_(127))), at);
					last_[size_t(channel)] = newest_ = note;
					break;
				case 2:
				case 3:
					midi.addEvent(juce::MidiMessage::noteOff(channel + 1, dice_(2) == 0 ? note : last_[size_t(channel)]), at);
					break;
				case 4:
					midi.addEvent(juce::MidiMessage::controllerEvent(channel + 1, 64, dice_(2) * 127), at);
					break;
				default:
					midi.addEvent(juce::MidiMessage::pitchWheel(channel + 1, dice_(16384)), at);
				}
			}
			for (auto const event : midi) { // in the order in which the plugin has them
				auto const message = event.getMessage();
				auto const channel = size_t(message.getChannel() - 1);
				if (message.isNoteOnOrOff()) {
					down_[channel][size_t(message.getNoteNumber())] = message.isNoteOn();
				}
				else if (message.isSustainPedalOn() || message.isSustainPedalOff()) {
					pedal_[channel] = message.isSustainPedalOn();
				}
			}
			juce::AudioBuffer<float> part(audio.getArrayOfWritePointers(), 2, frames);
			part.clear();
			{
				deluge::vst::RtAllocGuard const guard;
				if (dice_(4) == 0) {
					automated_ = dice_(3) == 0 ? dice_(8) : -1;
				}
				if (automated_ >= 0) {
					automate(plugin_, automated_, dice_.place());
				}
				plugin_.processBlock(part, midi);
			}
			blocks++;
			if (blocks % 16 == 0) {
				std::this_thread::yield();
			}
		}
	}

	SynthProcessor& plugin_;
	Dice dice_;
	std::thread thread_;
	std::atomic<bool> stop_{false};
	int frames_ = 512, automated_ = -1;
	double rate_ = 44100;
	std::array<std::array<bool, 128>, 16> down_{};
	std::array<bool, 16> pedal_{};
	std::array<int, 16> last_{};
	int newest_ = 60;
};
} // namespace

TEST_CASE("DeluQ: a wild session ends in silence, and saves what it plays", "[deluq][random]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	int const steps = fromEnvironment("DELUQ_RANDOM_STEPS", 400), first = fromEnvironment("DELUQ_RANDOM_SEED", 1);
	for (int seed = first; seed < first + 3; seed++) {
		INFO("DELUQ_RANDOM_SEED=" << seed << " DELUQ_RANDOM_STEPS=" << steps);
		Dice dice{std::mt19937(uint32_t(seed))};
		SynthProcessor plugin;
		auto& model = plugin.deluq().model;
		auto editor = std::make_unique<DeluqEditor>(plugin);
		Audio audio(plugin, uint32_t(seed) + 1000);
		deluge::vst::resetRtAllocViolationCounts();
		double const rates[] = {44100, 48000, 88200, 96000};
		int const sizes[] = {1, 32, 64, 128, 441, 512, 1024, 2048, 4096};
		audio.start(44100, 512);

		std::atomic<bool> done{false};
		std::atomic<int> saves{0}, broken{0};
		std::mutex latest;
		std::string state = saved(plugin);
		std::thread saver([&] {
			while (!done) {
				auto now = saved(plugin);
				broken += now.find("<delugeVstState") == std::string::npos || !now.ends_with("</delugeVstState>\n");
				saves++;
				{
					std::lock_guard const lock(latest);
					state = std::move(now);
				}
				std::this_thread::sleep_for(std::chrono::milliseconds(1));
			}
		});

		for (int step = 0; step < steps; step++) {
			auto& window = editor->window();
			switch (dice(14)) {
			case 0:
			case 1:
				window.button(ButtonKind::Tab, dice(kSynths)).press();
				break;
			case 2:
				window.button(dice(2) == 0 ? ButtonKind::Next : ButtonKind::Previous).press();
				break;
			case 3:
				window.act([&] { model.choosePreset(dice(int(presets().size()))); });
				break;
			case 4:
			case 5:
			case 6: {
				int const knob = dice(8);
				model.begin(knob);
				for (int i = dice(5); i >= 0; i--) {
					model.turn(knob, dice.place());
					std::this_thread::sleep_for(std::chrono::microseconds(dice(300)));
				}
				model.end(knob);
				break;
			}
			case 7:
				model.letGo(dice(8));
				break;
			case 8:
				window.act([&] { model.putBack(); });
				break;
			case 9:
				window.moveModel(dice(21));
				break;
			case 10: {
				std::string some;
				{
					std::lock_guard const lock(latest);
					some = state;
				}
				load(plugin, some);
				break;
			}
			case 11:
				if (dice(3) == 0) {
					audio.stop();
					audio.start(rates[dice(4)], sizes[dice(9)]);
				}
				break;
			case 12:
				if (dice(4) == 0) {
					editor.reset(); // closed and opened again
					editor = std::make_unique<DeluqEditor>(plugin);
				}
				break;
			default:
				if (window.synth() >= 0) {
					window.overlay().open(dice(2) == 0 ? Overlay::Kind::Presets : Overlay::Kind::Map, dice(2) == 0);
					if (dice(2) == 0) {
						window.overlay().choose(dice(40));
					}
				}
			}
			editor->window().refresh();
			model.tick();
			plugin.drainRetiredSnapshotsForUi();
			std::this_thread::sleep_for(std::chrono::microseconds(dice(2000)));
		}
		editor.reset();
		done = true;
		saver.join();
		// The audio thread takes the last sound before anything is compared
		int const at = audio.blocks;
		while (audio.blocks < at + 200) {
			std::this_thread::yield();
		}
		audio.finish();
		CHECK(broken == 0);
		CHECK(saves > 0);
		CHECK(deluge::vst::getRtAllocViolationCount() == 0);
		CHECK(deluge::vst::getRtDeallocViolationCount() == 0);
		INFO(model.name());
		if (model.synth() == 0) { // FM1-8P's RELEASE goes to 32 s, which isn't silent after four minutes
			turn(plugin, 5, 0);
		}
		auto const peaks = audio.tail(90);
		float const minute = *std::max_element(peaks.begin() + 50, peaks.begin() + 60), end = *std::max_element(peaks.begin() + 80, peaks.end());
		INFO("loudest from 50 to 60 s " << minute << ", from 80 to 90 s " << end);
		if (std::getenv("DELUQ_RANDOM_STEPS") != nullptr) {
			std::printf("seed %d: %s, peaks %g at first, %g around 55 s, %g around 85 s\n", seed, model.name().c_str(), peaks[0], minute, end);
			std::fflush(stdout);
		}
		if (model.synth() == 5) { // a string of M24's may ring for minutes, but quietly, and never more
			CHECK(minute < 0.05f);
			CHECK(end <= std::max(minute, 0.0001f));
		}
		else {
			CHECK(peaks.back() < 0.0001f);
		}
		plugin.releaseResources();
		// Where the host moved MODEL last, the unset knobs' places follow once it has rested for half a second
		model.tick();
		std::this_thread::sleep_for(std::chrono::milliseconds(600));
		model.tick();

		auto const last = saved(plugin);
		SynthProcessor again;
		load(again, last);
		CHECK(saved(again) == last);
		for (int i = 0; i < kKnobs; i++) {
			CHECK(std::abs(again.getParameters()[i]->getValue() - plugin.getParameters()[i]->getValue()) < 0.0000001f); // a sound keeps 32 bits of it
			CHECK(again.deluq().knobs[i].word().set() == plugin.deluq().knobs[i].word().set());
		}
		// What the audio thread plays, value by value, is what was saved
		CHECK(differences(soundIn(last), deluge::vst::DeluqTests::playing(plugin)) == "");
		CHECK(differences(soundIn(last), deluge::vst::DeluqTests::playing(again)) == "");
		SynthProcessor third; // and from the same start they sound the same
		load(third, last);
		load(plugin, last);
		CHECK(played(plugin, 48) == played(third, 48));
	}
}
