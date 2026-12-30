// DeluQ's plugin, as a host uses it: what it plays when it is new, which presets it takes, and that a saved set has its sound.
#include "DeluqEditor.h"
#include "DeluqPresetList.h"
#include "plugins/deluge_synth/SynthProcessor.h"
#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <fstream>
#include <iterator>
#include <map>
#include <memory>
#include <string>
#include <vector>

using deluge::vst::SynthProcessor;

namespace {
/// Two seconds, with a note held for the first.
std::vector<float> played(SynthProcessor& plugin, int note = 60) {
	constexpr int kBlock = 512;
	plugin.prepareToPlay(44100.0, kBlock);
	juce::AudioBuffer<float> audio(2, kBlock);
	std::vector<float> heard;
	for (int block = 0; block < 172; block++) {
		audio.clear();
		juce::MidiBuffer midi;
		if (block == 0) {
			midi.addEvent(juce::MidiMessage::noteOn(1, note, juce::uint8(100)), 0);
		}
		if (block == 86) {
			midi.addEvent(juce::MidiMessage::noteOff(1, note), 0);
		}
		plugin.processBlock(audio, midi);
		for (int i = 0; i < kBlock; i++) {
			heard.push_back(audio.getSample(0, i));
			heard.push_back(audio.getSample(1, i));
		}
	}
	plugin.releaseResources();
	return heard;
}
float loudest(std::vector<float> const& heard) {
	float peak = 0;
	for (float const sample : heard) {
		peak = std::max(peak, std::abs(sample));
	}
	return peak;
}
std::string fixture(char const* name) {
	std::ifstream in(std::string(DELUGE_VST_FIXTURES_DIR) + "/" + name, std::ios::binary);
	return {std::istreambuf_iterator<char>(in), {}};
}
} // namespace

TEST_CASE("DeluQ: a new one plays FM1-8P's SOUNDTRACK", "[deluq]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	SynthProcessor plugin;
	CHECK(plugin.getName() == "DeluQ");
	CHECK(plugin.getPatchName() == "T17 SOUNDTRACK");
	CHECK(plugin.getLastErrorText().empty());
	auto const heard = played(plugin);
	CHECK(loudest(heard) > 0.01f);

	SynthProcessor other;
	REQUIRE(other.loadDelugeXmlPreset(deluq::firstPreset().xml, deluq::firstPreset().name) == Error::NONE);
	CHECK(played(other) == heard);
}

TEST_CASE("DeluQ: every preset that comes with it loads and sounds", "[deluq]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	std::map<std::string, int> count;
	for (auto const& preset : deluq::presets()) {
		INFO(preset.synth << " " << preset.name);
		count[preset.synth]++;
		SynthProcessor plugin;
		REQUIRE(plugin.loadDelugeXmlPreset(preset.xml, preset.name) == Error::NONE);
		CHECK(plugin.getPatchName() == preset.name);
		CHECK(loudest(played(plugin)) > 0.001f);
	}
	CHECK(count == std::map<std::string, int>{{"FM1-8P", 32}, {"303", 5}, {"MINI", 8}, {"DRUM", 18}, {"RXL", 15}, {"M24", 32}});
}

// Those have a plugin of their own, by another developer.
TEST_CASE("DeluQ: a preset of the Deluge's own synths is refused, and what plays goes on", "[deluq]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	auto const& acid = *std::ranges::find(deluq::presets(), std::string("A02 ACID"), &deluq::Preset::name);
	SynthProcessor untouched;
	REQUIRE(untouched.loadDelugeXmlPreset(acid.xml, acid.name) == Error::NONE);
	auto const asBefore = played(untouched, 40);
	for (char const* const name : {"fm_bass.xml", "dx7_epiano.xml", "va_subtractive_lead.xml"}) {
		INFO(name);
		REQUIRE(!fixture(name).empty());
		SynthProcessor plugin;
		REQUIRE(plugin.loadDelugeXmlPreset(acid.xml, acid.name) == Error::NONE);
		CHECK(plugin.loadDelugeXmlPreset(fixture(name), name) != Error::NONE);
		CHECK(plugin.getLastErrorText() == deluq::kNotOurs);
		CHECK(plugin.getPatchName() == "A02 ACID");
		CHECK(played(plugin, 40) == asBefore);
		REQUIRE(plugin.loadDelugeXmlPreset(acid.xml, acid.name) == Error::NONE);
		CHECK(plugin.getLastErrorText().empty());
	}
}

TEST_CASE("DeluQ: a saved set has its sound, and the preset's name", "[deluq]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	for (char const* const name : {"T01 PIANO 1", "A02 ACID", "A01 FAT BASS", "D02 SNARE", "R01 KICK", "M02 SOFT BRASS"}) {
		INFO(name);
		auto const& preset = *std::ranges::find(deluq::presets(), std::string(name), &deluq::Preset::name);
		juce::MemoryBlock saved;
		{
			SynthProcessor plugin;
			REQUIRE(plugin.loadDelugeXmlPreset(preset.xml, preset.name) == Error::NONE);
			plugin.getStateInformation(saved);
		}
		SynthProcessor direct;
		REQUIRE(direct.loadDelugeXmlPreset(preset.xml, preset.name) == Error::NONE);
		SynthProcessor again;
		again.setStateInformation(saved.getData(), int(saved.getSize()));
		CHECK(again.getPatchName() == name);
		CHECK(again.getLastErrorText().empty());
		CHECK(played(again, 48) == played(direct, 48));
	}
}

// A host plays the other tracks later by the latency that a plugin reports: at every rate a note has to be heard that long after it is
// sent, no more and no less.
TEST_CASE("DeluQ: a note is as late as the plugin says, at every rate and block size", "[deluq]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	auto const& kick = *std::ranges::find(deluq::presets(), std::string("R01 KICK"), &deluq::Preset::name);
	constexpr double kSentAt = 0.1; // seconds
	auto const heardAfter = [&](double rate, int block) {
		SynthProcessor plugin;
		REQUIRE(plugin.loadDelugeXmlPreset(kick.xml, kick.name) == Error::NONE);
		plugin.prepareToPlay(rate, block);
		int const sentAt = int(std::lround(kSentAt * rate));
		juce::AudioBuffer<float> audio(2, block);
		int heard = -1;
		for (int at = 0; heard < 0 && at < int(rate); at += block) {
			audio.clear();
			juce::MidiBuffer midi;
			if (sentAt >= at && sentAt < at + block) {
				midi.addEvent(juce::MidiMessage::noteOn(1, 60, juce::uint8(127)), sentAt - at);
			}
			plugin.processBlock(audio, midi);
			for (int i = 0; heard < 0 && i < block; i++) {
				heard = std::abs(audio.getSample(0, i)) > 0.02f ? at + i : -1;
			}
		}
		REQUIRE(heard >= 0);
		double const late = (heard - sentAt - plugin.getLatencySamples()) / rate;
		plugin.releaseResources();
		return late;
	};
	double const itsAttack = heardAfter(44100.0, 512);
	CHECK(itsAttack >= 0);
	CHECK(itsAttack < 0.003);
	for (double const rate : {44100.0, 48000.0, 88200.0, 96000.0}) {
		for (int const block : {64, 100, 512}) {
			INFO(rate << " Hz, blocks of " << block);
			CHECK(std::abs(heardAfter(rate, block) - itsAttack) < 0.0002);
		}
	}
}

TEST_CASE("DeluQ: its window opens, and takes a preset dropped on it", "[deluq]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	SynthProcessor plugin;
	std::unique_ptr<juce::AudioProcessorEditor> const editor(plugin.createEditor());
	auto* const window = dynamic_cast<deluq::DeluqEditor*>(editor.get());
	REQUIRE(window != nullptr);
	CHECK(window->getWidth() > 0);
	auto const& acid = *std::ranges::find(deluq::presets(), std::string("A02 ACID"), &deluq::Preset::name);
	juce::TemporaryFile const file(".XML");
	REQUIRE(file.getFile().replaceWithText(juce::String(acid.xml.data(), acid.xml.size())));
	juce::StringArray const dropped{file.getFile().getFullPathName()};
	CHECK(window->isInterestedInFileDrag(dropped));
	CHECK_FALSE(window->isInterestedInFileDrag({"loop.wav"}));
	window->filesDropped(dropped, 0, 0);
	CHECK(plugin.getPatchName() == file.getFile().getFileNameWithoutExtension().toStdString());
	CHECK(plugin.getLastErrorText().empty());
}
