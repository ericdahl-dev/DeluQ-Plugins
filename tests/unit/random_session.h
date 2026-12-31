#pragma once

// A long, wild session with a plugin, the same choices for the same seed: the window's hand on this thread, the host's
// automation, notes and transport on an audio thread, saves on a third, and audio that stops and starts again at other
// rates and block sizes. DELUGE_VST_RANDOM_STEPS and DELUGE_VST_RANDOM_SEED make it longer or another.

#include "host_shim/memory_shim.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <juce_audio_processors/juce_audio_processors.h>
#include <random>
#include <string>
#include <thread>

namespace random_session {

inline int fromEnvironment(const char* name, int otherwise) {
	const char* const text = std::getenv(name);
	return text != nullptr ? std::atoi(text) : otherwise;
}

inline std::string fixture(const char* name) {
	std::ifstream in(std::string(DELUGE_VST_FIXTURES_DIR) + "/" + name, std::ios::binary);
	return {std::istreambuf_iterator<char>(in), {}};
}

inline std::string saved(juce::AudioProcessor& plugin) {
	juce::MemoryBlock state;
	plugin.getStateInformation(state);
	return state.toString().toStdString();
}

struct Dice {
	std::mt19937 engine;
	int operator()(int below) { return static_cast<int>(engine() % static_cast<uint32_t>(below)); }
	float place() { return static_cast<float>((*this)(1001)) / 1000.0f; }
};

inline void moveSomething(juce::AudioProcessor& plugin, Dice& dice) {
	auto& all = plugin.getParameters();
	all[dice(all.size())]->setValueNotifyingHost(dice.place());
}

/// The host's audio: blocks one after another until it is told to stop, on a thread of its own.
class Audio final : private juce::AudioPlayHead {
public:
	Audio(juce::AudioProcessor& plugin, uint32_t seed) : plugin_(plugin), dice_{std::mt19937(seed)} {
		plugin_.setPlayHead(this);
	}
	~Audio() override {
		finish();
		plugin_.setPlayHead(nullptr);
	}

	void start(double rate, int frames) {
		plugin_.prepareToPlay(rate, frames);
		frames_ = frames;
		rate_ = rate;
		stop_ = false;
		thread_ = std::thread([this] { run(); });
	}
	void stop() {
		finish();
		plugin_.releaseResources();
		down_ = {}; // whoever holds a key lets go while there is no audio, and the plugin never hears of it
		pedal_ = {};
	}
	/// Stops the thread and leaves the plugin prepared.
	void finish() {
		stop_ = true;
		if (thread_.joinable()) {
			thread_.join();
		}
	}
	/// Lets go of every key and pedal as a player would, one release for each key however often it was pressed.
	void letGo() {
		juce::MidiBuffer midi;
		for (int channel = 0; channel < 16; ++channel) {
			for (int note = 0; note < 128; ++note) {
				if (down_[static_cast<std::size_t>(channel)][static_cast<std::size_t>(note)]) {
					midi.addEvent(juce::MidiMessage::noteOff(channel + 1, note), 0);
				}
			}
			if (pedal_[static_cast<std::size_t>(channel)]) {
				midi.addEvent(juce::MidiMessage::controllerEvent(channel + 1, 64, 0), 0);
			}
		}
		block(midi, frames_, 0.0f);
	}
	/// The loudest sample of `seconds` with nothing coming in, from this thread.
	float listen(double seconds) {
		juce::MidiBuffer none;
		float peak = 0.0f;
		for (double at = 0.0; at < seconds; at += frames_ / rate_) {
			peak = std::max(peak, block(none, frames_, 0.0f));
		}
		return peak;
	}

	std::atomic<int> blocks{0};
	std::atomic<int> badSamples{0};

private:
	juce::Optional<PositionInfo> getPosition() const override {
		PositionInfo info;
		info.setBpm(bpm_);
		info.setPpqPosition(ppq_);
		info.setIsPlaying(playing_);
		return info;
	}

	float block(juce::MidiBuffer& midi, int frames, float input) {
		juce::AudioBuffer<float> part(audio_.getArrayOfWritePointers(), 2, frames);
		for (int i = 0; i < frames; ++i) {
			part.setSample(0, i, input * (dice_.place() - 0.5f));
			part.setSample(1, i, input * (dice_.place() - 0.5f));
		}
		{
			const deluge::vst::RtAllocGuard guard;
			plugin_.processBlock(part, midi);
		}
		for (int channel = 0; channel < 2; ++channel) {
			for (int i = 0; i < frames; ++i) {
				badSamples += std::isfinite(part.getSample(channel, i)) ? 0 : 1;
			}
		}
		ppq_ += playing_ ? (frames / rate_) * (bpm_ / 60.0) : 0.0;
		++blocks;
		return part.getMagnitude(0, frames);
	}

	void run() {
		juce::MidiBuffer midi;
		midi.ensureSize(65536);
		while (!stop_) {
			midi.clear();
			const int frames = dice_(4) == 0 ? 1 + dice_(frames_) : frames_; // a host may give less than it said
			for (int i = dice_(2048) < std::max(2 * frames, 64) ? dice_(8) : 0; i > 0; --i) {
				const int channel = dice_(8) == 0 ? dice_(16) : 0;
				const int at = dice_(frames);
				const int note = dice_(4) == 0 ? newest_ : 30 + dice_(60); // often the newest key again
				switch (dice_(7)) {
				case 0:
				case 1:
					midi.addEvent(juce::MidiMessage::noteOn(channel + 1, note, static_cast<juce::uint8>(1 + dice_(127))), at);
					newest_ = note;
					break;
				case 2:
				case 3:
					midi.addEvent(juce::MidiMessage::noteOff(channel + 1, note), at);
					break;
				case 4:
					midi.addEvent(juce::MidiMessage::controllerEvent(channel + 1, 64, dice_(2) * 127), at);
					break;
				case 5:
					midi.addEvent(juce::MidiMessage::channelPressureChange(channel + 1, dice_(128)), at);
					break;
				default:
					midi.addEvent(juce::MidiMessage::pitchWheel(channel + 1, dice_(16384)), at);
				}
			}
			for (const auto event : midi) { // in the order in which the plugin gets them
				const auto message = event.getMessage();
				const auto channel = static_cast<std::size_t>(message.getChannel() - 1);
				if (message.isNoteOnOrOff()) {
					down_[channel][static_cast<std::size_t>(message.getNoteNumber())] = message.isNoteOn();
				}
				else if (message.isController()) {
					pedal_[channel] = message.getControllerValue() >= 64;
				}
			}
			if (dice_(64) == 0) {
				playing_ = dice_(3) != 0;
				bpm_ = 40.0 + dice_(200);
				ppq_ = dice_(2) == 0 ? dice_(6400) / 100.0 : ppq_;
			}
			if (dice_(4) == 0) {
				moveSomething(plugin_, dice_);
			}
			(void)block(midi, frames, dice_(8) == 0 ? 0.0f : 1.0f);
			if (blocks % 16 == 0) {
				std::this_thread::yield();
			}
		}
	}

	juce::AudioProcessor& plugin_;
	Dice dice_;
	std::thread thread_;
	std::atomic<bool> stop_{false};
	juce::AudioBuffer<float> audio_{2, 4096};
	int frames_ = 512;
	double rate_ = 44100.0;
	double bpm_ = 120.0;
	double ppq_ = 0.0;
	bool playing_ = false;
	std::array<std::array<bool, 128>, 16> down_{};
	std::array<bool, 16> pedal_{};
	int newest_ = 60;
};

/// Runs the session. `act(dice)` does one thing that only this plugin has. The plugin is left prepared, with the audio
/// thread gone and everything it was given taken in.
template <typename Plugin, typename Act>
void run(Plugin& plugin, Audio& audio, Dice& dice, int steps, Act act) {
	constexpr std::array<double, 4> kRates{44100.0, 48000.0, 88200.0, 96000.0};
	constexpr std::array<int, 9> kSizes{1, 32, 64, 128, 441, 512, 1024, 2048, 4096};
	std::unique_ptr<juce::AudioProcessorEditor> editor(plugin.createEditor());
	audio.start(44100.0, 512);

	std::atomic<bool> done{false};
	std::atomic<int> saves{0};
	std::atomic<int> broken{0};
	std::thread saver([&] {
		while (!done) {
			broken += juce::parseXML(juce::String(saved(plugin))) == nullptr ? 1 : 0;
			++saves;
			std::this_thread::sleep_for(std::chrono::milliseconds(1));
		}
	});

	for (int step = 0; step < steps; ++step) {
		switch (dice(10)) {
		case 0:
			if (dice(3) == 0) {
				audio.stop();
				audio.start(kRates[static_cast<std::size_t>(dice(4))], kSizes[static_cast<std::size_t>(dice(9))]);
			}
			break;
		case 1:
			if (dice(4) == 0) {
				editor.reset();
				editor.reset(plugin.createEditor());
			}
			break;
		case 2: { // undo in the host, or a project opened over this one
			const auto state = saved(plugin);
			plugin.setStateInformation(state.data(), static_cast<int>(state.size()));
			break;
		}
		case 3:
		case 4:
		case 5:
			moveSomething(plugin, dice);
			break;
		default:
			act(dice);
		}
		juce::Timer::callPendingTimersSynchronously();
		plugin.drainRetiredSnapshotsForUi();
		std::this_thread::sleep_for(std::chrono::microseconds(dice(2000)));
	}
	editor.reset();
	done = true;
	saver.join();
	const int at = audio.blocks;
	while (audio.blocks < at + 50) {
		std::this_thread::yield();
	}
	audio.finish();
	plugin.flushPendingPresetForTesting();
	for (int i = 0; i < 5; ++i) { // the host hears of what the plugin changed by itself
		juce::Thread::sleep(40);
		juce::Timer::callPendingTimersSynchronously();
	}
	CHECK(broken == 0);
	CHECK(saves > 0);
}

/// What is saved opens as the same settings, and saves as the same again.
/// `isKept(id)` is false for what the sound has no use for now, which the Deluge's files leave out.
template <typename Plugin, typename IsKept>
void checkReopens(Plugin& plugin, IsKept isKept) {
	const auto state = saved(plugin);
	Plugin again;
	again.setStateInformation(state.data(), static_cast<int>(state.size()));
	for (int i = 0; i < plugin.getParameters().size(); ++i) {
		// A switch or a list can be anywhere between its places, and only the place is saved
		const auto place = [i](Plugin& p) {
			auto* const parameter = dynamic_cast<juce::RangedAudioParameter*>(p.getParameters()[i]);
			return parameter->convertTo0to1(parameter->convertFrom0to1(parameter->getValue()));
		};
		const auto id = dynamic_cast<juce::AudioProcessorParameterWithID*>(plugin.getParameters()[i])->paramID;
		if (id == "stutter_trig" || !isKept(id)) { // the first is held, not set
			continue;
		}
		INFO("parameter " << id << " was " << place(plugin) << ", opens as " << place(again));
		CHECK(std::abs(place(again) - place(plugin)) < 0.0001f);
	}
	// The first save can hold what the firmware corrects when it opens a sound, such as a sample in ring modulation
	const auto settled = saved(again);
	Plugin third;
	third.setStateInformation(settled.data(), static_cast<int>(settled.size()));
	CHECK(saved(third) == settled);
}

} // namespace random_session
