// The eight knobs as a host has them: engine/hosted/README.md, "Numbers for a host".
#include "deluq_test_tools.h"
#include "host_shim/memory_shim.h"

using namespace deluq_test;
using deluq::Who;
namespace numbered = hosted::numbered;

namespace {
float placeOf(SynthProcessor& plugin, int knob) {
	return plugin.getParameters()[knob]->getValue();
}
bool isSet(SynthProcessor& plugin, int knob) {
	return plugin.deluq().knobs[knob].word().set();
}
std::string textOf(SynthProcessor& plugin, int knob) {
	return plugin.getParameters()[knob]->getCurrentValueAsText().toStdString();
}
int countOf(std::string const& text, std::string const& part) {
	int count = 0;
	for (size_t at = text.find(part); at != std::string::npos; at = text.find(part, at + 1)) {
		count++;
	}
	return count;
}
} // namespace

TEST_CASE("DeluQ knobs: a host sees eight, named and numbered alike for every synth", "[deluq][knobs]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	SynthProcessor plugin;
	for (auto const& [synth, name] : std::vector<std::pair<std::string, std::string>>{{"FM1-8P", "T17 SOUNDTRACK"}, {"M24", "M02 SOFT BRASS"}}) {
		plugin.deluq().model.choosePreset(presetNamed(synth, name));
		REQUIRE(plugin.getParameters().size() == 8);
		for (int i = 0; i < 8; i++) {
			auto* const parameter = dynamic_cast<juce::RangedAudioParameter*>(plugin.getParameters()[i]);
			REQUIRE(parameter != nullptr);
			CHECK(parameter->getName(100) == "Knob " + juce::String(i + 1));
			CHECK(parameter->getParameterID() == juce::String(10001 + i));
			CHECK(uint32_t(parameter->getParameterID().hashCode()) == numbered::vst3Id(10001 + i));
			CHECK_FALSE(parameter->isDiscrete());
			CHECK(parameter->getDefaultValue() == 0.5f);
		}
	}
	plugin.deluq().model.choosePreset(presetNamed("FM1-8P", "T17 SOUNDTRACK"));
	CHECK(textOf(plugin, 0) == "CUTOFF 442 Hz");
	CHECK(plugin.getParameters()[0]->getText(plugin.getParameters()[0]->getValue(), 6) == "CUTOFF");
	CHECK(plugin.getApvts().getParameter("lpf_freq") != nullptr); // the Sound's own work on inside
}

TEST_CASE("DeluQ knobs: a new sound's stand where the preset has them, unset, and the host is told once", "[deluq][knobs]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	Clock clock;
	SynthProcessor plugin;
	Host host(plugin);
	plugin.deluq().model.choosePreset(presetNamed("DRUM", "D02 SNARE"));
	auto const told = host.taken();
	CHECK(told.size() > 4);
	CHECK(std::ranges::count_if(told, [](auto const& one) { return one.ends_with('[') || one.ends_with(']'); }) == 0);
	for (int i = 0; i < 8; i++) {
		CHECK_FALSE(isSet(plugin, i));
	}
	plugin.deluq().model.choosePreset(presetNamed("DRUM", "D02 SNARE"));
	CHECK(host.taken().empty());
}

TEST_CASE("DeluQ knobs: which value of the host's sets one", "[deluq][knobs]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	Clock clock;
	SynthProcessor plugin;
	Host host(plugin);
	float const before = placeOf(plugin, 0);
	plugin.deluq().model.choosePreset(presetNamed("DRUM", "D02 SNARE"));
	float const now = placeOf(plugin, 0);
	REQUIRE(std::abs(before - now) > 0.01f);
	auto& knob = plugin.deluq().knobs[0];
	(void)host.taken();

	SECTION("what it was told doesn't") {
		knob.setValue(now + 0.0000005f);
		CHECK_FALSE(isSet(plugin, 0));
	}
	SECTION("what it was told before, just now, is an echo: once, and it is told again") {
		knob.setValue(before);
		CHECK_FALSE(isSet(plugin, 0));
		CHECK(placeOf(plugin, 0) == now);
		CHECK(host.heard.empty()); // not from the audio thread
		plugin.deluq().model.tick();
		CHECK(host.taken() == std::vector<std::string>{"1 ="});
		CHECK(host.values[0] == now);
		knob.setValue(before); // for that telling once more
		CHECK_FALSE(isSet(plugin, 0));
		knob.setValue(before);
		CHECK(isSet(plugin, 0));
	}
	SECTION("the same after half a second does") {
		clock += 501;
		knob.setValue(before);
		CHECK(isSet(plugin, 0));
		CHECK(placeOf(plugin, 0) == before);
	}
	SECTION("any other does, and it is the host's") {
		knob.setValue(0.75f);
		CHECK(knob.word().who == Who::Host);
		CHECK(knob.movedByHost());
		clock += 1000;
		CHECK_FALSE(knob.movedByHost());
		knob.setValue(now); // a set one takes everything
		CHECK(placeOf(plugin, 0) == now);
		CHECK(isSet(plugin, 0));
	}
	SECTION("what isn't a number is the bottom") {
		knob.setValue(std::nanf(""));
		CHECK(placeOf(plugin, 0) == 0.0f);
	}
}

TEST_CASE("DeluQ knobs: the player's hand is one gesture, and letting go is another", "[deluq][knobs]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	Clock clock;
	SynthProcessor plugin;
	Host host(plugin);
	auto& model = plugin.deluq().model;
	float const own = placeOf(plugin, 2);
	model.begin(2);
	model.turn(2, 0.25f);
	model.turn(2, 0.5f);
	plugin.getParameters()[2]->setValue(0.25f); // the host sends back what it just heard
	model.turn(2, own);                         // even the preset's own value is a set one
	model.end(2);
	CHECK(host.taken() == std::vector<std::string>{"3 [", "3 =", "3 =", "3 =", "3 ]"});
	CHECK(plugin.deluq().knobs[2].word().who == Who::Window);
	CHECK(model.knob(2).set);
	CHECK(model.knob(2).place == model.knob(2).preset);
	turn(plugin, 2, 0.9f);
	(void)host.taken();
	model.letGo(2);
	CHECK(host.taken() == std::vector<std::string>{"3 [", "3 =", "3 ]"});
	CHECK(host.values[2] == own);
	CHECK_FALSE(isSet(plugin, 2));
	model.letGo(2);
	CHECK(host.taken().empty());
}

TEST_CASE("DeluQ knobs: a turned one is heard, let go of it isn't, and the rest is the same to the byte", "[deluq][knobs]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	for (auto const& [synth, name] : std::vector<std::pair<std::string, std::string>>{
	         {"FM1-8P", "T17 SOUNDTRACK"}, {"303", "A02 ACID"}, {"MINI", "A01 FAT BASS"}, {"DRUM", "D02 SNARE"}, {"RXL", "R01 KICK"}, {"M24", "M02 SOFT BRASS"}}) {
		INFO(synth);
		SynthProcessor plugin;
		plugin.deluq().model.choosePreset(presetNamed(synth, name));
		auto const own = played(plugin, 48);
		int const knob = synth == "M24" ? 1 : 0;
		float const to = placeOf(plugin, knob) > 0.5f ? 0.2f : 0.8f;
		automate(plugin, knob, to);
		CHECK(played(plugin, 48) != own);
		plugin.deluq().model.letGo(knob);
		plugin.deluq().model.choosePreset(presetNamed(synth, name));
		CHECK(played(plugin, 48) == own);
	}
}

TEST_CASE("DeluQ knobs: every preset's own places play what the preset plays", "[deluq][knobs]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	int const all = int(deluq::presets().size());
	for (int i = 0; i < all; i += 7) {
		INFO(deluq::presets()[size_t(i)].name);
		SynthProcessor plugin;
		plugin.deluq().model.choosePreset(i);
		auto const own = played(plugin, 48);
		plugin.deluq().model.choosePreset(i);
		for (int knob = 0; knob < 8; knob++) {
			CHECK(plugin.deluq().model.knob(knob).place == placeOf(plugin, knob));
			turn(plugin, knob, placeOf(plugin, knob));
		}
		CHECK(played(plugin, 48) == own);
	}
}

TEST_CASE("DeluQ knobs: a set has the set ones, and no others", "[deluq][knobs][saved]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	SynthProcessor plugin;
	plugin.deluq().model.choosePreset(presetNamed("303", "A02 ACID"));
	CHECK(countOf(saved(plugin), "hostedControl") == 0);
	automate(plugin, 0, 0.75f);
	turn(plugin, 4, 0.1f);
	std::string const state = saved(plugin);
	CHECK(countOf(state, "hostedControl") == 2);
	CHECK(countOf(state, "hostedControl1=") == 1);
	CHECK(countOf(state, "hostedControl5=") == 1);
	auto const heard = played(plugin, 40);

	SynthProcessor again;
	Host host(again);
	load(again, state);
	for (int i = 0; i < 8; i++) {
		CHECK(isSet(again, i) == (i == 0 || i == 4));
		CHECK(placeOf(again, i) == placeOf(plugin, i)); // before it returns: the wrapper reads them right after
	}
	CHECK(again.deluq().knobs[0].word().who == Who::Set);
	CHECK(saved(again) == state);
	CHECK(played(again, 40) == heard);
	automate(again, 0, 0.75f); // what it has already
	CHECK(again.deluq().knobs[0].word().who == Who::Set);
}

// A song's knob stands on any of 2^32 places, a host's on fewer.
TEST_CASE("DeluQ knobs: a sound of DeluQ's with set knobs is written again as it was", "[deluq][knobs][saved]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	SynthProcessor plugin;
	plugin.deluq().model.choosePreset(presetNamed("MINI", "A05 SAW LEAD"));
	turn(plugin, 0, 0.3f);
	std::string xml = plugin.exportDelugeXmlPreset();
	xml = std::regex_replace(xml, std::regex("hostedControl1=\"0x[0-9A-F]*\""), "hostedControl1=\"0xE1234567\"");
	REQUIRE(plugin.loadDelugeXmlPreset(xml, "MINE") == Error::NONE);
	CHECK(plugin.exportDelugeXmlPreset() == xml);
	turn(plugin, 1, 0.3f);
	CHECK(plugin.exportDelugeXmlPreset().find("hostedControl1=\"0xE1234567\"") != std::string::npos);
}

TEST_CASE("DeluQ knobs: MODEL moved in the window lets go of the others, back where it was of none", "[deluq][knobs][m24]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	Clock clock;
	SynthProcessor plugin;
	auto& model = plugin.deluq().model;
	model.choosePreset(presetNamed("M24", "M02 SOFT BRASS"));
	auto const map = model.asked().map();
	REQUIRE(map.size() == 21);
	int const own = model.asked().mapPlaceNow(plugin.deluq().knobs);
	turn(plugin, 1, 0.9f);
	automate(plugin, 5, 0.9f);

	model.begin(0);
	model.turn(0, model.asked().mapValue((own + 1) % 21));
	CHECK(isSet(plugin, 1)); // while it is held they stay
	model.turn(0, model.asked().mapValue(own));
	model.end(0);
	CHECK_FALSE(isSet(plugin, 0));
	CHECK(isSet(plugin, 1));
	CHECK(isSet(plugin, 5));
	CHECK_FALSE(model.offer());

	Host host(plugin);
	turn(plugin, 0, model.asked().mapValue((own + 1) % 21));
	CHECK(isSet(plugin, 0));
	for (int i = 1; i < 8; i++) {
		INFO(i);
		CHECK_FALSE(isSet(plugin, i));
		CHECK(placeOf(plugin, i) == model.knob(i).place); // the new model's own
	}
	CHECK(std::ranges::count(host.heard, "2 =") == 1);
	model.letGo(0); // the preset's model
	CHECK(model.asked().mapPlaceNow(plugin.deluq().knobs) == own);
}

TEST_CASE("DeluQ knobs: MODEL moved by the host lets go of none, and the host hears of the new places when it rests", "[deluq][knobs][m24]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	Clock clock;
	SynthProcessor plugin;
	auto& model = plugin.deluq().model;
	model.choosePreset(presetNamed("M24", "M02 SOFT BRASS"));
	int const own = model.asked().mapPlaceNow(plugin.deluq().knobs);
	turn(plugin, 2, 0.9f);
	clock += 1000;
	Host host(plugin);
	auto const places = [&] {
		std::vector<float> all;
		for (int i = 1; i < 8; i++) {
			all.push_back(placeOf(plugin, i));
		}
		return all;
	};
	auto const before = places();
	int const other = (own + 8) % 21;
	automate(plugin, 0, model.asked().mapValue(other));
	model.tick();
	clock += 400;
	automate(plugin, 0, model.asked().mapValue(other + 1));
	model.tick();
	clock += 499;
	model.tick();
	CHECK(host.heard.empty());
	CHECK(places() == before);
	CHECK(model.knob(1).place != before[0]); // the window has them at once
	clock += 1;
	model.tick();
	CHECK_FALSE(host.taken().empty());
	CHECK(isSet(plugin, 2));
	for (int i = 1; i < 8; i++) {
		CHECK(placeOf(plugin, i) == model.knob(i).place);
	}
	CHECK_FALSE(model.offer());
}

TEST_CASE("DeluQ knobs: what is idle says why", "[deluq][knobs]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	SynthProcessor plugin;
	auto& model = plugin.deluq().model;
	model.choosePreset(presetNamed("MINI", "A01 FAT BASS"));
	CHECK_FALSE(model.knob(3).idle);
	turn(plugin, 2, 0.0f); // no contour, so its times do nothing
	CHECK(model.knob(3).idle);
	CHECK(model.knob(3).why == "NO EFFECT");
	model.choosePreset(presetNamed("DRUM", "D03 CLOSED HAT"));
	int withReason = 0;
	for (int i = 0; i < 8; i++) {
		auto const knob = model.knob(i);
		withReason += knob.idle && !knob.why.empty() && knob.why != "NO EFFECT";
	}
	CHECK(withReason > 0);
	for (int i = 0; i < 32; i++) { // FM1-8P with its amp as a gate: the value says it
		model.choosePreset(i);
		if (model.knob(3).idle) {
			CHECK(model.knob(3).text == "GATE");
			CHECK(model.knob(3).why.empty());
		}
	}
}

// ---- the audio thread

TEST_CASE("DeluQ knobs: the next sound's wait while the last one still plays", "[deluq][knobs][audio]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	SynthProcessor plugin;
	plugin.prepareToPlay(44100.0, 512);
	Played audio;
	juce::MidiBuffer midi;
	midi.addEvent(juce::MidiMessage::noteOn(1, 60, juce::uint8(100)), 0);
	for (int i = 0; i < 40; i++) {
		audio.block(plugin, midi);
	}
	UnpatchedParamSet* set = nullptr;
	ParamManagerForTimeline manager;
	REQUIRE(manager.setupWithPatching() == Error::NONE);
	set = manager.getUnpatchedParamSet();
	auto const knob1 = [&] { return set->getValue(deluge::modulation::params::UNPATCHED_HOSTED_1); };
	auto& knobs = plugin.deluq().knobs;
	uint32_t const sound = knobs[0].word().sound;
	turn(plugin, 0, 0.25f);
	knobs.play(sound + 1, *set);
	CHECK(knob1() == hosted::Slot::kUnset);
	knobs.play(sound, *set);
	CHECK(knob1() == numbered::positionOf(0.25f));
	plugin.deluq().model.choosePreset(presetNamed("303", "A02 ACID"));
	CHECK(knobs[0].word().sound == sound + 1);
	turn(plugin, 0, 0.75f);
	knobs.play(sound, *set);
	CHECK(knob1() == numbered::positionOf(0.25f));
	knobs.play(sound + 1, *set);
	CHECK(knob1() == numbered::positionOf(0.75f));
	plugin.releaseResources();
}

namespace {
/// The largest bend of the wave between two samples, over what it is before: a cut stands out in it.
float roughness(std::vector<float> const& audio, size_t from, size_t to) {
	float most = 0;
	for (size_t i = std::max<size_t>(from, 4); i < to; i += 2) {
		most = std::max(most, std::abs(audio[i] - 2 * audio[i - 2] + audio[i - 4]));
	}
	return most;
}
} // namespace

TEST_CASE("DeluQ: another sound while a note is held makes no click", "[deluq][audio]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	for (int const frames : {32, 512, 2048}) {
		for (int const wait : {40, 41, 43}) {
			INFO("blocks of " << frames << ", after " << wait);
			SynthProcessor plugin;
			plugin.deluq().model.choosePreset(presetNamed("M24", "M13 TWO SINES")); // smooth: any corner shows
			plugin.prepareToPlay(44100.0, frames);
			Played audio;
			juce::MidiBuffer midi;
			midi.addEvent(juce::MidiMessage::noteOn(1, 45, juce::uint8(100)), 0);
			for (int i = 0; i < wait * 512; i += frames) {
				audio.block(plugin, midi, frames);
			}
			size_t const at = audio.audio.size();
			REQUIRE(audio.loudest(at / 2) > 0.02f);
			plugin.deluq().model.chooseSynth(1);
			for (int i = 0; i < 8192; i += frames) {
				audio.block(plugin, midi, frames);
			}
			CHECK(roughness(audio.audio, at, audio.audio.size()) < 1.5f * roughness(audio.audio, at / 2, at));
			CHECK(audio.loudest(audio.audio.size() - 512) < 0.001f); // and it has gone
			plugin.releaseResources();
		}
	}
}

TEST_CASE("DeluQ: a note that comes while the last sound fades plays on the next one", "[deluq][audio]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	SynthProcessor plugin;
	plugin.deluq().model.choosePreset(presetNamed("M24", "M13 TWO SINES"));
	plugin.prepareToPlay(44100.0, 128);
	Played audio;
	juce::MidiBuffer midi;
	midi.addEvent(juce::MidiMessage::noteOn(1, 45, juce::uint8(100)), 0);
	for (int i = 0; i < 100; i++) {
		audio.block(plugin, midi, 128);
	}
	plugin.deluq().model.choosePreset(presetNamed("303", "A05 DRIVEN"));
	midi.addEvent(juce::MidiMessage::noteOn(1, 60, juce::uint8(100)), 64);
	for (int i = 0; i < 100; i++) {
		audio.block(plugin, midi, 128);
	}
	CHECK(audio.loudest(audio.audio.size() - 2000) > 0.01f);
	plugin.releaseResources();
}

TEST_CASE("DeluQ: the audio thread takes no memory for knobs, automation or another sound", "[deluq][audio][rt_safety]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	if (!deluge::vst::hasGlobalNewRtTrap()) {
		SKIP("a sanitizer has taken new and delete");
	}
	SynthProcessor plugin;
	plugin.prepareToPlay(48000.0, 256);
	juce::AudioBuffer<float> audio(2, 256);
	juce::MidiBuffer midi, none;
	midi.addEvent(juce::MidiMessage::noteOn(1, 60, juce::uint8(100)), 10);
	midi.addEvent(juce::MidiMessage::noteOn(1, 64, juce::uint8(100)), 200);
	auto& model = plugin.deluq().model;
	deluge::vst::resetRtAllocViolationCounts();
	for (int synth = 0; synth < 12; synth++) {
		model.chooseSynth(synth % 6);
		turn(plugin, 1, 0.4f);
		for (int block = 0; block < 20; block++) {
			deluge::vst::RtAllocGuard const guard;
			for (int i = 0; i < 8; i++) {
				plugin.getParameters()[i]->setValue(float(block * 8 + i) / 160.0f); // as the VST3 wrapper does before it renders
			}
			plugin.processBlock(audio, block == 0 ? midi : none);
		}
	}
	CHECK(deluge::vst::getRtAllocViolationCount() == 0);
	CHECK(deluge::vst::getRtDeallocViolationCount() == 0);
	plugin.releaseResources();
}
