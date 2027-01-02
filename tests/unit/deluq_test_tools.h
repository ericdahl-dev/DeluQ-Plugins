// For DeluQ's tests: a clock that they set, a host that notes what it is told, and the plugin's sound.
#pragma once
#include "plugins/deluq/DeluqPlugin.h"
#include "plugins/deluq/DeluqPresetList.h"
#include "plugins/deluq/firmware13/Firmware13.h"
#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <fstream>
#include <iterator>
#include <regex>
#include <string>
#include <vector>

namespace deluq_test {
using deluq::Plugin;

/// The engine behind the interface, for what no shell asks of it.
inline deluge::vst::Firmware13& firmware(Plugin& plugin) {
	return static_cast<deluge::vst::Firmware13&>(plugin.engine());
}

inline uint32_t time = 100000;
struct Clock {
	Clock() {
		deluq::clockMs = +[] { return time; };
	}
	~Clock() { deluq::clockMs = &juce::Time::getMillisecondCounter; }
	void operator+=(uint32_t ms) { time += ms; }
};

/// What the host hears: "3 = 0.25", "3 [" and "3 ]" for a gesture. Knobs from 1.
struct Host final : juce::AudioProcessorListener {
	explicit Host(Plugin& plugin) : plugin_(plugin) { plugin.addListener(this); }
	~Host() override { plugin_.removeListener(this); }
	void audioProcessorParameterChanged(juce::AudioProcessor*, int index, float value) override {
		heard.push_back(std::to_string(index + 1) + " =");
		values[size_t(index)] = value;
	}
	void audioProcessorChanged(juce::AudioProcessor*, ChangeDetails const&) override {}
	void audioProcessorParameterChangeGestureBegin(juce::AudioProcessor*, int index) override { heard.push_back(std::to_string(index + 1) + " ["); }
	void audioProcessorParameterChangeGestureEnd(juce::AudioProcessor*, int index) override { heard.push_back(std::to_string(index + 1) + " ]"); }
	std::vector<std::string> taken() { return std::exchange(heard, {}); }
	std::vector<std::string> heard;
	std::array<float, 8> values{};

private:
	Plugin& plugin_;
};

inline int presetNamed(std::string const& synth, std::string const& name) {
	auto const& all = deluq::presets();
	auto const at = std::ranges::find_if(all, [&](auto const& preset) { return preset.synth == synth && preset.name == name; });
	REQUIRE(at != all.end());
	return int(at - all.begin());
}
inline std::string saved(Plugin& plugin) {
	juce::MemoryBlock state;
	plugin.getStateInformation(state);
	return {static_cast<char const*>(state.getData()), state.getSize()};
}
inline void load(Plugin& plugin, std::string const& state) {
	plugin.setStateInformation(state.data(), int(state.size()));
}
/// The window's hand: one hold, one value.
inline void turn(Plugin& plugin, int knob, float value) {
	auto& model = plugin.model;
	model.begin(knob);
	model.turn(knob, value);
	model.end(knob);
}
/// The host's, as JUCE's VST3 wrapper gives it.
inline void automate(Plugin& plugin, int knob, float value) {
	auto& parameter = *plugin.getParameters()[knob];
	if (!juce::approximatelyEqual(parameter.getValue(), value)) {
		parameter.setValue(value);
	}
}

struct Played {
	std::vector<float> audio;
	void block(Plugin& plugin, juce::MidiBuffer& midi, int frames = 512) {
		juce::AudioBuffer<float> buffer(2, frames);
		buffer.clear();
		plugin.processBlock(buffer, midi);
		for (int i = 0; i < frames; i++) {
			audio.push_back(buffer.getSample(0, i));
			audio.push_back(buffer.getSample(1, i));
		}
		midi.clear();
	}
	[[nodiscard]] float loudest(size_t from = 0) const {
		float peak = 0;
		for (size_t i = from; i < audio.size(); i++) {
			peak = std::max(peak, std::abs(audio[i]));
		}
		return peak;
	}
};
/// Two seconds with a note held for the first.
inline std::vector<float> played(Plugin& plugin, int note = 60) {
	plugin.prepareToPlay(44100.0, 512);
	Played all;
	juce::MidiBuffer midi;
	for (int block = 0; block < 172; block++) {
		if (block == 0) {
			midi.addEvent(juce::MidiMessage::noteOn(1, note, juce::uint8(100)), 0);
		}
		if (block == 86) {
			midi.addEvent(juce::MidiMessage::noteOff(1, note), 0);
		}
		all.block(plugin, midi);
	}
	plugin.releaseResources();
	return all.audio;
}
} // namespace deluq_test
