// DeluQ's plugin, as a host uses it: what it plays when it is new, which presets it takes, and that a saved set has its sound.
#include "DeluqEditor.h"
#include "DeluqPresetList.h"
#include "plugins/deluge_synth/SynthProcessor.h"
#include <algorithm>
#include <bit>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <map>
#include <memory>
#include <sstream>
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

// What saved sets need of every later DeluQ. The saved sets were written by DeluQ as it was at 0fd247d (December 30, 2026), with
// DELUQ_WRITE_FIXTURES set, and the list of parameters when the eight knobs of version 1 took the place of the trial's 134: don't write
// them again to make a test pass, or those sets are what breaks.
TEST_CASE("DeluQ: its parameters keep their numbers, names and ranges", "[deluq][saved]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	SynthProcessor plugin;
	std::vector<std::string> now;
	for (auto* const parameter : plugin.getParameters()) {
		auto* const ranged = dynamic_cast<juce::RangedAudioParameter*>(parameter);
		REQUIRE(ranged != nullptr);
		auto const& range = ranged->getNormalisableRange();
		juce::String line;
		line << parameter->getParameterIndex() << " " << ranged->getParameterID();
		for (float const value : {range.start, range.end, range.interval, range.skew, ranged->getDefaultValue()}) {
			line << " " << juce::String(value, 5);
		}
		now.push_back(line.toStdString());
	}
	std::string const path = std::string(DELUGE_VST_FIXTURES_DIR) + "/deluq_parameters.txt";
	if (std::getenv("DELUQ_WRITE_FIXTURES") != nullptr) {
		std::ofstream out(path, std::ios::binary);
		for (auto const& line : now) {
			out << line << "\n";
		}
	}
	std::ifstream in(path);
	std::vector<std::string> kept;
	for (std::string line; std::getline(in, line);) {
		kept.push_back(line);
	}
	REQUIRE(kept.size() >= 8);
	REQUIRE(now.size() >= kept.size()); // new ones go to the end
	for (size_t i = 0; i < kept.size(); i++) {
		CHECK(now[i] == kept[i]);
	}
}

TEST_CASE("DeluQ: a set saved by an earlier DeluQ has its sound, and is saved again as it was", "[deluq][saved]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	bool const write = std::getenv("DELUQ_WRITE_FIXTURES") != nullptr;
	std::string const dir = std::string(DELUGE_VST_FIXTURES_DIR) + "/";
	std::map<std::string, std::string> sounds;
	{
		std::istringstream in(fixture("deluq_saved_sounds.txt"));
		for (std::string file, sum; in >> file >> sum;) {
			sounds[file] = sum;
		}
	}
	std::ofstream written;
	if (write) {
		written.open(dir + "deluq_saved_sounds.txt", std::ios::binary);
	}
	for (auto const& [file, name] : std::map<std::string, std::string>{{"deluq_saved_fm18p.xml", "T17 SOUNDTRACK"},
	                                                                   {"deluq_saved_303.xml", "A02 ACID"},
	                                                                   {"deluq_saved_mini.xml", "A01 FAT BASS"},
	                                                                   {"deluq_saved_drum.xml", "D02 SNARE"},
	                                                                   {"deluq_saved_rxl.xml", "R01 KICK"},
	                                                                   {"deluq_saved_m24.xml", "M10 SOFT KEYS"}}) {
		INFO(file);
		auto const& preset = *std::ranges::find(deluq::presets(), name, &deluq::Preset::name);
		if (write) { // the preset with a filter and a delay of the Deluge's set by hand
			SynthProcessor plugin;
			REQUIRE(plugin.loadDelugeXmlPreset(preset.xml, preset.name) == Error::NONE);
			for (auto const& [id, to] : std::map<char const*, float>{{"lpf_freq", 0.6f}, {"delay_feedback", 0.4f}}) {
				REQUIRE(plugin.getApvts().getParameter(id) != nullptr);
				plugin.getApvts().getParameter(id)->setValueNotifyingHost(to);
			}
			(void)played(plugin);
			juce::MemoryBlock saved;
			plugin.getStateInformation(saved);
			std::ofstream(dir + file, std::ios::binary).write(static_cast<char const*>(saved.getData()), std::streamsize(saved.getSize()));
		}
		std::string const set = fixture(file.c_str());
		REQUIRE(!set.empty());
		SynthProcessor plugin;
		plugin.setStateInformation(set.data(), int(set.size()));
		CHECK(plugin.getPatchName() == name);
		CHECK(plugin.getLastErrorText().empty());
		juce::MemoryBlock again;
		plugin.getStateInformation(again);
		// The output's trim of 0 dB comes back from the host's 0 to 1 as 0.0000007 on 64-bit ARM; all else is the same text
		std::string resaved(static_cast<char const*>(again.getData()), again.getSize());
		std::string const trim = "outputTrimDb=\"";
		size_t const from = resaved.find(trim) + trim.size();
		REQUIRE(from < resaved.size());
		size_t const length = resaved.find('"', from) - from;
		CHECK(std::abs(std::stod(resaved.substr(from, length))) < 0.00001);
		resaved.replace(from, length, "0");
		CHECK(resaved == set);
		uint64_t sum = 14695981039346656037ull; // FNV-1a over the samples, which are the same on every machine at 44.1 kHz
		auto const heard = played(plugin, 48);
		for (float const sample : heard) {
			sum = (sum ^ std::bit_cast<uint32_t>(sample + 0.0f)) * 1099511628211ull;
		}
		SynthProcessor plain;
		REQUIRE(plain.loadDelugeXmlPreset(preset.xml, preset.name) == Error::NONE);
		CHECK(played(plain, 48) != heard);
		if (write) {
			written << file << " " << sum << "\n";
		}
		else {
			CHECK(std::to_string(sum) == sounds[file]);
		}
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
