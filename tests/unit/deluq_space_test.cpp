// DeluQ Space, as a host uses it: what a return track gets back is the song's reverb or HAZE, at every rate, and a saved set has it again.
#include "SpaceProcessor.h"
#include "haze/haze_texture.h"
#include "common/denormal_guard.h"
#include "host_shim/memory_shim.h"
#include "plugins/deluge_fx/FxProcessor.h"
#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <memory>
#include <random>
#include <string>
#include <vector>

using deluq::space::SpaceProcessor;
using hosted::haze::Control;
using hosted::haze::Mode;

namespace {
using Heard = std::vector<hazelib::FloatFrame>;

juce::RangedAudioParameter& parameter(juce::AudioProcessor& plugin, juce::String const& name) {
	for (auto* const its : plugin.getParameters()) {
		if (its->getName(100) == name) {
			return *dynamic_cast<juce::RangedAudioParameter*>(its);
		}
	}
	FAIL("no parameter " << name);
	throw 0;
}
void set(juce::AudioProcessor& plugin, juce::String const& name, float value) {
	auto& its = parameter(plugin, name);
	its.setValueNotifyingHost(its.convertTo0to1(value));
}

struct Head final : juce::AudioPlayHead {
	double bpm = 120;
	juce::Optional<PositionInfo> getPosition() const override {
		PositionInfo position;
		position.setBpm(bpm);
		return position;
	}
};

/// What comes back, in blocks of these lengths in turn, prepared for the longest.
Heard played(juce::AudioProcessor& plugin, Heard const& in, double rate = 44100, std::vector<int> const& blocks = {512}) {
	plugin.prepareToPlay(rate, *std::ranges::max_element(blocks));
	Heard out(in.size());
	juce::MidiBuffer midi;
	size_t turn = 0;
	for (size_t at = 0; at < in.size();) {
		int const frames = int(std::min(in.size() - at, size_t(blocks[turn++ % blocks.size()])));
		juce::AudioBuffer<float> audio(2, frames);
		for (int i = 0; i < frames; i++) {
			audio.setSample(0, i, in[at + size_t(i)].l);
			audio.setSample(1, i, in[at + size_t(i)].r);
		}
		plugin.processBlock(audio, midi);
		for (int i = 0; i < frames; i++) {
			out[at + size_t(i)] = {audio.getSample(0, i), audio.getSample(1, i)};
		}
		at += size_t(frames);
	}
	return out;
}

/// A second of noise that comes and goes, different left and right, then silence.
Heard noise(float peak, size_t frames = 3 * 44100) {
	std::mt19937 random(7);
	std::uniform_real_distribution<float> sample(-peak, peak);
	Heard sound(frames);
	for (size_t i = 0; i < std::min<size_t>(44100, frames); i++) {
		float const swell = 0.5f + 0.5f * std::sin(float(i) * 0.0009f);
		sound[i].l = sample(random) * swell;
		sound[i].r = sample(random) * swell;
	}
	return sound;
}
Heard times(Heard sound, float gain) {
	for (auto& frame : sound) {
		frame.l *= gain;
		frame.r *= gain;
	}
	return sound;
}
double energy(Heard const& sound) {
	double sum = 0;
	for (auto const& frame : sound) {
		sum += double(frame.l) * frame.l + double(frame.r) * frame.r;
	}
	return sum;
}
/// How far what differs is under what was expected, dB. heard comes `late` frames later.
double under(Heard const& heard, Heard const& expected, size_t late = 0) {
	Heard differs(expected.size() - late), whole(expected.size() - late);
	for (size_t i = 0; i < differs.size(); i++) {
		whole[i] = expected[i];
		differs[i] = {heard[i + late].l - expected[i].l, heard[i + late].r - expected[i].r};
	}
	REQUIRE(energy(whole) > 0.001);
	return 10 * std::log10((energy(differs) + 1e-30) / energy(whole));
}

std::string stateOf(juce::AudioProcessor& plugin) {
	juce::MemoryBlock state;
	plugin.getStateInformation(state);
	return {static_cast<char const*>(state.getData()), state.getSize()};
}
void load(juce::AudioProcessor& plugin, std::string const& state) {
	plugin.setStateInformation(state.data(), int(state.size()));
}
} // namespace

// A host stores automation by these numbers, and a value as a place between the least and the most. A line may only be added at the end.
TEST_CASE("DeluQ Space: its parameters keep their numbers, order and steps", "[space]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	SpaceProcessor plugin;
	std::string list;
	for (auto* const its : plugin.getParameters()) {
		auto const& one = *dynamic_cast<juce::RangedAudioParameter*>(its);
		auto const& range = one.getNormalisableRange();
		list += (one.getParameterID() + "|" + one.getName(100) + "|" + juce::String(range.start) + "|" + juce::String(range.end) + "|"
		         + juce::String(one.isDiscrete() ? one.getNumSteps() : 0) + "|" + one.getText(one.getDefaultValue(), 100) + "\n")
		            .toStdString();
	}
	CHECK(list == R"(1|Effect|0|1|2|REVERB
101|Reverb Model|0|2|3|2 PLATE
102|Reverb Room|0|1|0|30 of 50
103|Reverb Damping|0|1|0|36 of 50
104|Reverb Width|0|1|0|50 of 50
105|Reverb High-pass|0|1|0|20 Hz
106|Reverb Low-pass|0|1|0|17700 Hz
201|HAZE Mode|0|1|2|GRANULAR
202|HAZE Freeze|0|1|2|OFF
211|Grain Position|0|100|0|15 %
212|Grain Size|0|100|0|71 %
213|Grain Pitch|-24|24|0|0 st
214|Grain Density|0|100|0|50 %
215|Grain Smooth|0|100|0|70 %
216|Grain Feedback|0|100|0|25 %
217|Grain Reverb|0|100|0|35 %
218|Grain Return|0|55|0|0 dB
221|Echo Time|0|11|12|1/8.
222|Echo Loop|0|11|12|1/4
223|Echo Pitch|-24|24|0|0 st
224|Echo Blur|0|100|0|0 %
225|Echo Tone|0|100|0|OPEN
226|Echo Feedback|0|100|0|35 %
227|Echo Reverb|0|100|0|10 %
228|Echo Return|0|55|0|0 dB
219|Grain Spread|0|100|0|90 %
)");
}

TEST_CASE("DeluQ Space: what a value says can be typed in", "[space]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	SpaceProcessor plugin;
	for (auto* const its : plugin.getParameters()) {
		INFO(its->getName(100));
		for (int step = 0; step <= 50; step++) {
			auto const said = its->getText(float(step) / 50, 100);
			CHECK(said.isNotEmpty());
			CHECK(its->getText(its->getValueForText(said), 100) == said);
		}
	}
	auto const typed = [&](char const* name, char const* text) {
		auto& its = parameter(plugin, name);
		return its.getText(its.getValueForText(text), 100);
	};
	CHECK(typed("Grain Return", "-6") == "-6 dB");
	CHECK(typed("Grain Return", "OFF") == "OFF");
	CHECK(typed("Echo Pitch", "7") == "+7 st");
	CHECK(typed("Echo Time", "1/8T") == "1/8T");
	CHECK(typed("Reverb High-pass", "200") == "200 Hz");
}

// deluge_fx's reverbReturn was measured against the engine: its level is the song's.
TEST_CASE("DeluQ Space: the reverb is the song's, in all three models", "[space]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	auto const in = noise(0.25f);
	for (int model = 0; model < 3; model++) {
		INFO("model " << model);
		deluge::vst::FxProcessor engine;
		auto const root = juce::parseXML(juce::String(stateOf(engine)));
		REQUIRE(root != nullptr);
		root->setAttribute("reverbReturn", 1);
		auto* const reverb = root->getChildByName("reverb");
		REQUIRE(reverb != nullptr);
		reverb->setAttribute("model", model);
		reverb->setAttribute("room", 0.5);
		reverb->setAttribute("damp", 0.25);
		reverb->setAttribute("width", 0.75);
		reverb->setAttribute("hpf", 0.125);
		reverb->setAttribute("lpf", 0.625);
		load(engine, root->toString().toStdString());

		SpaceProcessor plugin;
		set(plugin, "Reverb Model", float(model));
		set(plugin, "Reverb Room", 0.5f);
		set(plugin, "Reverb Damping", 0.25f);
		set(plugin, "Reverb Width", 0.75f);
		set(plugin, "Reverb High-pass", 0.125f);
		set(plugin, "Reverb Low-pass", 0.625f);
		REQUIRE(plugin.getLatencySamples() == engine.getLatencySamples());
		double const differs = under(played(plugin, in, 44100, {512, 1, 700, 64}), played(engine, in));
		INFO(differs << " dB");
		CHECK(differs < -90);
	}
}

TEST_CASE("DeluQ Space: HAZE is the engine's own, in both modes and frozen", "[space]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	auto const in = noise(0.5f, 2064 * 64);
	// The engine's gets it as a host's rate converter hands it on, in whole numbers. HAZE's memory has 16 bits: the last bit of one sample
	// decides now and then how it is kept, and the feedback goes on with that. Without this step the two are 66 dB apart, nearly all of it in the
	// quiet end.
	auto handedOn = in;
	for (auto& frame : handedOn) {
		for (float* const side : {&frame.l, &frame.r}) {
			*side = float(deluge::vst::floatToQ31Clamped(*side / 8)) * (8 / 2147483648.0f);
		}
	}
	for (Mode const mode : {Mode::granular, Mode::delay}) {
		for (bool const freezes : {false, true}) {
			INFO("mode " << int(mode) << (freezes ? ", frozen" : ""));
			hosted::haze::Settings settings;
			settings.mode = mode;
			settings.set(mode, Control::pitch, 5);
			settings.set(mode, Control::reverb, 60);
			settings.set(mode, Control::level, 52);
			Head head;
			head.bpm = 97;

			// The engine's, in renders of 64
			auto const texture = std::make_unique<hosted::haze::Texture>();
			Heard expected(in.size());
			for (size_t at = 0; at + 64 <= in.size(); at += 64) {
				texture->set(hosted::haze::soundOf(settings, 44100 * 60 / head.bpm / 4, 0));
				texture->freeze(freezes && at >= 512 * 64);
				texture->render(&handedOn[at], &expected[at], 64);
			}

			SpaceProcessor plugin;
			plugin.setPlayHead(&head);
			set(plugin, "Effect", 1);
			set(plugin, "HAZE Mode", float(mode));
			juce::String const one = mode == Mode::granular ? "Grain " : "Echo ";
			set(plugin, one + "Pitch", 5);
			set(plugin, one + "Reverb", 60);
			set(plugin, one + "Return", 52);
			Heard heard;
			plugin.prepareToPlay(44100, 64);
			juce::MidiBuffer midi;
			for (size_t at = 0; at + 64 <= in.size(); at += 64) {
				set(plugin, "HAZE Freeze", freezes && at >= 512 * 64 ? 1.0f : 0.0f);
				juce::AudioBuffer<float> audio(2, 64);
				for (int i = 0; i < 64; i++) {
					audio.setSample(0, i, in[at + size_t(i)].l);
					audio.setSample(1, i, in[at + size_t(i)].r);
				}
				plugin.processBlock(audio, midi);
				for (int i = 0; i < 64; i++) {
					heard.push_back({audio.getSample(0, i), audio.getSample(1, i)});
				}
			}
			double const differs = under(heard, expected, size_t(plugin.getLatencySamples()));
			INFO(differs << " dB");
			CHECK(differs < -110);
		}
	}
}

TEST_CASE("DeluQ Space: an echo is in time with the host, later by what the plugin reports, at every rate", "[space]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	Head head;
	head.bpm = 100;
	for (double const rate : {44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0}) {
		for (int const block : {32, 64, 100, 512, 4096}) {
			INFO(rate << " Hz, blocks of " << block);
			SpaceProcessor plugin;
			plugin.setPlayHead(&head);
			set(plugin, "Effect", 1);
			set(plugin, "HAZE Mode", 1);
			set(plugin, "Echo Time", 5); // 1/8: 0.3 s
			set(plugin, "Echo Feedback", 0);
			set(plugin, "Echo Reverb", 0);
			// A soft pulse a millisecond wide
			Heard in(size_t(rate * 0.6));
			double const sentAt = 0.1 * rate;
			for (size_t i = 0; i < in.size(); i++) {
				double const x = (double(i) - sentAt) / (0.0005 * rate);
				in[i].l = in[i].r = float(0.5 * std::exp(-x * x));
			}
			auto const heard = played(plugin, in, rate, {block});
			size_t top = 1;
			for (size_t i = 1; i + 1 < heard.size(); i++) {
				top = heard[i].l > heard[top].l ? i : top;
			}
			REQUIRE(heard[top].l > 0.1f);
			double const before = heard[top - 1].l, at = heard[top].l, after = heard[top + 1].l;
			double const between = 0.5 * (before - after) / (before - 2 * at + after); // the top of a parabola through the three
			double const late = double(top) + between - sentAt - plugin.getLatencySamples();
			INFO(late / rate << " s");
			CHECK(std::abs(late / rate - 0.3) < 0.0001);
		}
	}
}

TEST_CASE("DeluQ Space: the reverb is as loud and as long at every rate", "[space]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	auto const levels = [](double rate) {
		SpaceProcessor plugin;
		Heard in(size_t(rate * 2));
		for (size_t i = 0; i < size_t(rate / 2); i++) {
			double const t = double(i) / rate;
			in[i].l = in[i].r = float(0.3 * std::sin(6.283185307 * 700 * t) * std::sin(6.283185307 * t)); // begins and ends at nothing
		}
		auto const heard = played(plugin, in, rate);
		size_t const from = size_t(plugin.getLatencySamples()), middle = from + size_t(rate / 2);
		Heard const during(heard.begin() + long(from), heard.begin() + long(middle));
		Heard const after(heard.begin() + long(middle), heard.begin() + long(middle + size_t(rate)));
		return std::array{10 * std::log10(energy(during) / rate), 10 * std::log10(energy(after) / rate)};
	};
	auto const expected = levels(44100);
	CHECK(expected[0] > -60);
	for (double const rate : {48000.0, 88200.0, 96000.0}) {
		INFO(rate);
		auto const now = levels(rate);
		CHECK(std::abs(now[0] - expected[0]) < 0.1);
		CHECK(std::abs(now[1] - expected[1]) < 0.1);
	}
}

// Many tracks add up on a return, and a DAW doesn't cut what is over full scale there.
TEST_CASE("DeluQ Space: a return that is over full scale isn't cut", "[space]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	SpaceProcessor plugin;
	auto const quiet = played(plugin, noise(0.25f));
	auto const loud = played(plugin, times(noise(0.25f), 16));
	CHECK(under(loud, times(quiet, 16)) < -80);
}

TEST_CASE("DeluQ Space: nothing of what is sent comes out as it was", "[space]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	for (int effect = 0; effect < 2; effect++) {
		INFO(effect);
		SpaceProcessor plugin;
		set(plugin, "Effect", float(effect));
		set(plugin, "HAZE Mode", 1);
		set(plugin, "Reverb Model", 0); // the other two answer at once, with what their diffusers let through
		Heard in(44100);
		in[1000] = {0.9f, 0.9f};
		auto const heard = played(plugin, in);
		auto const at = size_t(1000 + plugin.getLatencySamples());
		for (size_t i = at - 40; i < at + 40; i++) {
			REQUIRE(std::abs(heard[i].l) < 0.001f);
		}
		CHECK(energy(heard) > 0.00001);
	}
	SpaceProcessor off;
	set(off, "Effect", 1);
	set(off, "Grain Return", 0);
	CHECK(energy(played(off, noise(0.5f))) == 0);
}

TEST_CASE("DeluQ Space: a change of effect or model goes through silence, not a click", "[space]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	SpaceProcessor plugin;
	plugin.prepareToPlay(44100, 64);
	juce::MidiBuffer midi;
	juce::AudioBuffer<float> audio(2, 64);
	double phase = 0;
	float last = 0, step = 0, peak = 0;
	auto const run = [&](int blocks) {
		for (int block = 0; block < blocks; block++) {
			for (int i = 0; i < 64; i++) {
				phase += 6.283185307 * 110 / 44100;
				audio.setSample(0, i, float(0.5 * std::sin(phase)));
				audio.setSample(1, i, float(0.5 * std::sin(phase)));
			}
			plugin.processBlock(audio, midi);
			for (int i = 0; i < 64; i++) {
				float const now = audio.getSample(0, i);
				step = std::max(step, std::abs(now - last));
				peak = std::max(peak, std::abs(now));
				last = now;
			}
		}
	};
	run(700);
	for (auto const& [name, value] : std::initializer_list<std::pair<char const*, float>>{
	         {"Effect", 1.0f}, {"HAZE Mode", 1.0f}, {"Effect", 0.0f}, {"Reverb Model", 2.0f}, {"Reverb Model", 0.0f}}) {
		INFO(name << " " << value);
		step = peak = 0;
		set(plugin, name, value);
		run(700);
		CHECK(peak > 0.001f);
		CHECK(step < 0.06f * peak + 0.001f); // the tone itself moves 0.016 of its peak from one sample to the next
	}
}

TEST_CASE("DeluQ Space: a saved set has every value again", "[space]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	SpaceProcessor plugin, other;
	std::mt19937 random(3);
	std::uniform_real_distribution<float> place(0, 1);
	for (int time = 0; time < 50; time++) {
		for (auto* const its : plugin.getParameters()) {
			its->setValueNotifyingHost(place(random));
		}
		set(plugin, "HAZE Freeze", 0);
		auto const state = stateOf(plugin);
		set(other, "HAZE Freeze", 1);
		load(other, state);
		CHECK(stateOf(other) == state);
		for (int i = 0; i < plugin.getParameters().size(); i++) {
			INFO(plugin.getParameters()[i]->getName(100));
			CHECK(std::abs(plugin.getParameters()[i]->getValue() - other.getParameters()[i]->getValue()) < 1e-6f);
		}
	}
}

// This text is one that sets hold. It, and what a song's file has, must be read by every later version.
TEST_CASE("DeluQ Space: it reads the song's own two elements", "[space]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	SpaceProcessor plugin;
	load(plugin, R"(<?xml version="1.0" encoding="UTF-8"?>
<deluqSpace version="1" effect="1">
	<reverb roomSize="1073741824" dampening="0" width="2147483647" hpf="536870912" lpf="1610612736" pan="0" model="2">
		<compressor attack="327244" release="936" volume="-21474836" shape="-601295438" syncLevel="5" />
	</reverb>
	<deluqHaze mode="1" spread="40" position0="10" size0="20" pitch0="-12" density0="40" smooth0="50" feedback0="60" reverb0="70" return0="0"
		position1="3" size1="4" pitch1="7" density1="9" smooth1="80" feedback1="11" reverb1="12" return1="55" />
</deluqSpace>)");
	auto const says = [&](char const* name) { return parameter(plugin, name).getCurrentValueAsText().toStdString(); };
	CHECK(says("Effect") == "HAZE");
	CHECK(says("Reverb Model") == "3 DIGITAL");
	CHECK(says("Reverb Room") == "25 of 50");
	CHECK(says("Reverb Damping") == "0 of 50");
	CHECK(says("Reverb Width") == "50 of 50");
	CHECK(parameter(plugin, "Reverb High-pass").getValue() == 0.25f);
	CHECK(parameter(plugin, "Reverb Low-pass").getValue() == 0.75f);
	CHECK(says("HAZE Mode") == "DELAY");
	CHECK(says("Grain Spread") == "40 %");
	CHECK(says("Grain Position") == "10 %");
	CHECK(says("Grain Pitch") == "-12 st");
	CHECK(says("Grain Return") == "OFF");
	CHECK(says("Echo Time") == "1/8T");
	CHECK(says("Echo Loop") == "1/16.");
	CHECK(says("Echo Pitch") == "+7 st");
	CHECK(says("Echo Return") == "+6 dB");

	auto const before = stateOf(plugin);
	for (char const* const damaged : {"", "no text", "<deluqSpace", "<deluqSpace version=\"1\" effect=\"1\"><reverb model=\"2\"/>", "<song><reverb model=\"1\"/></song>", "\xff\xfe\x00\x01"}) {
		load(plugin, damaged);
		CHECK(stateOf(plugin) == before);
	}
	// A later version's, with what this one doesn't know and values it doesn't have
	load(plugin, R"(<deluqSpace version="9" effect="7" more="1"><reverb model="9" roomSize="-5"/><new/><deluqHaze mode="4" pitch0="99" return1="-3"/></deluqSpace>)");
	CHECK(says("Effect") == "REVERB");
	CHECK(says("Reverb Model") == "1 CLASSIC");
	CHECK(says("Reverb Room") == "0 of 50");
	CHECK(says("Reverb Damping") == "36 of 50");
	CHECK(says("HAZE Mode") == "GRANULAR");
	CHECK(says("Grain Pitch") == "+24 st");
	CHECK(says("Echo Return") == "OFF");
	CHECK(says("Grain Position") == "15 %");
}

TEST_CASE("DeluQ Space: the audio thread takes and frees no memory, whatever is turned", "[space]") {
	if (!deluge::vst::hasGlobalNewRtTrap()) {
		SKIP("Not with a sanitizer, which has its own new");
	}
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	std::mt19937 random(11);
	std::uniform_real_distribution<float> place(0, 1);
	for (double const rate : {44100.0, 96000.0}) {
		SpaceProcessor plugin;
		Head head;
		plugin.setPlayHead(&head);
		plugin.prepareToPlay(rate, 256);
		juce::AudioBuffer<float> audio(2, 256);
		juce::MidiBuffer midi;
		deluge::vst::resetRtAllocViolationCounts();
		for (int block = 0; block < 600; block++) {
			if (block % 8 == 0) {
				for (auto* const its : plugin.getParameters()) {
					its->setValueNotifyingHost(place(random));
				}
				head.bpm = 20 + 300 * place(random);
			}
			for (int i = 0; i < 256; i++) {
				audio.setSample(0, i, place(random) - 0.5f);
				audio.setSample(1, i, place(random) - 0.5f);
			}
			{
				deluge::vst::RtAllocGuard const guard;
				plugin.processBlock(audio, midi);
			}
			for (int i = 0; i < 256; i++) {
				REQUIRE(std::isfinite(audio.getSample(0, i)));
			}
		}
		CHECK(deluge::vst::getRtAllocViolationCount() == 0);
		CHECK(deluge::vst::getRtDeallocViolationCount() == 0);
	}
}

TEST_CASE("DeluQ Space: bypassed it is silent, and stopped it forgets", "[space]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	SpaceProcessor plugin;
	plugin.prepareToPlay(44100, 512);
	juce::MidiBuffer midi;
	juce::AudioBuffer<float> audio(2, 512);
	auto const fill = [&](float value) {
		for (int i = 0; i < 512; i++) {
			audio.setSample(0, i, i % 2 ? value : -value);
			audio.setSample(1, i, i % 3 ? value : -value);
		}
	};
	for (int block = 0; block < 40; block++) {
		fill(0.5f);
		plugin.processBlock(audio, midi);
	}
	CHECK(audio.getMagnitude(0, 512) > 0);
	juce::AudioBuffer<float> none(2, 0);
	plugin.processBlock(none, midi);
	plugin.processBlockBypassed(none, midi);
	fill(0.5f);
	plugin.processBlockBypassed(audio, midi);
	CHECK(audio.getMagnitude(0, 512) == 0);
	plugin.reset();
	for (int block = 0; block < 10; block++) {
		audio.clear();
		plugin.processBlock(audio, midi);
		CHECK(audio.getMagnitude(0, 512) == 0);
	}
}

TEST_CASE("DeluQ Space: it sounds no longer than it says", "[space]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	// The loudest in the second that begins 12 s after what was sent has ended
	auto const after12 = [](juce::AudioProcessor& plugin) {
		auto const heard = played(plugin, noise(0.5f, 14 * 44100));
		float peak = 0;
		for (size_t i = 13 * 44100; i < heard.size(); i++) {
			peak = std::max(peak, std::abs(heard[i].l));
		}
		return peak;
	};
	for (int mode = 0; mode < 2; mode++) {
		juce::String const one = mode == 0 ? "Grain " : "Echo ";
		INFO(one);
		SpaceProcessor plugin;
		set(plugin, "Effect", 1);
		set(plugin, "HAZE Mode", float(mode));
		set(plugin, one + "Reverb", 100);
		set(plugin, one + "Feedback", 0);
		CHECK(plugin.getTailLengthSeconds() == 12);
		CHECK(after12(plugin) < 0.0001f);
		set(plugin, one + "Feedback", 100);
		CHECK(std::isinf(plugin.getTailLengthSeconds()));
		CHECK(after12(plugin) > 0.01f);
	}
	for (int model = 0; model < 3; model++) {
		INFO("model " << model);
		SpaceProcessor plugin;
		set(plugin, "Reverb Model", float(model));
		set(plugin, "Reverb Damping", 0);
		set(plugin, "Reverb Room", 0.75f);
		CHECK(plugin.getTailLengthSeconds() == 12);
		CHECK(after12(plugin) < 0.0001f);
		set(plugin, "Reverb Room", 1);
		CHECK(std::isinf(plugin.getTailLengthSeconds()));
	}
}

TEST_CASE("DeluQ Space: its window opens", "[space]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	SpaceProcessor plugin;
	std::unique_ptr<juce::AudioProcessorEditor> const editor(plugin.createEditor());
	REQUIRE(editor != nullptr);
	CHECK(editor->getWidth() > 0);
	CHECK(editor->getHeight() > 0);
}
