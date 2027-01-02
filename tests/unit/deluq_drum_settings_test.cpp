// DRUM's noise slope, EQ and noise width, which came with the third version of its record: they are heard, and a set and a preset keep them.
// The sounds themselves are compared with the board's in tests/board.
#include "deluq_test_tools.h"
#include "host_shim/memory_shim.h"
#include <set>

using namespace deluq_test;
// Two sounds are compared in double brackets, or a failure would print every sample.

namespace {
/// D02 SNARE's 18 values, as every version of the record begins after its number.
constexpr char const* kSnare = "36122e3e60414c260140005c0e0000000045";
struct Case {
	char const* what;
	char const* record; ///< after "DRUM", in hex: the version, then the values
};
std::string recordOf(std::string const& version, std::string const& more) {
	return "4452554d" + version + kSnare + more;
}
std::string presetWith(std::string const& record) {
	std::string const text(deluq::presets()[size_t(presetNamed("DRUM", "D02 SNARE"))].xml);
	return std::regex_replace(text, std::regex("hostedRecord=\"[^\"]*\""), "hostedRecord=\"" + record + "\"");
}
std::string recordIn(std::string const& text) {
	std::smatch found;
	REQUIRE(std::regex_search(text, found, std::regex("hostedRecord=\"([^\"]*)\"")));
	return found[1];
}
std::vector<float> playedFrom(std::string const& preset) {
	SynthProcessor plugin;
	REQUIRE(plugin.loadDelugeXmlPreset(preset, "MINE") == Error::NONE);
	return played(plugin);
}
std::vector<float> playedFromPreset(char const* name) {
	return playedFrom(std::string(deluq::presets()[size_t(presetNamed("DRUM", name))].xml));
}
/// What follows LEVEL: CLICK, N SLOPE, EQ FREQ, EQ GAIN, N WIDTH.
constexpr Case kHeard[]{
    {"slope", "0040404000"}, {"a straight slope", "007f404000"}, {"more of the EQ", "0000406400"}, {"less of it", "0000401400"},
    {"another frequency", "0000646400"}, {"width", "0000404040"}, {"all four", "00462d5f50"}, {"all at their most", "007f7f7f7f"},
};
} // namespace

TEST_CASE("DeluQ DRUM: the slope, the EQ and the width are heard", "[deluq][drum]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	std::set<std::vector<float>> different{playedFromPreset("D01 KICK"), playedFromPreset("D02 SNARE")};
	for (auto const& [what, values] : kHeard) {
		INFO(what);
		auto const heard = playedFrom(presetWith(recordOf("03", values)));
		CHECK(std::ranges::all_of(heard, [](float sample) { return std::isfinite(sample) && std::abs(sample) <= 1; }));
		CHECK(different.insert(heard).second); // neither a preset nor one of the others
		float sides = 0;
		for (size_t i = 0; i < heard.size(); i += 2) {
			sides = std::max(sides, std::abs(heard[i] - heard[i + 1]));
		}
		CHECK((sides > 0.001f) == (std::string_view(values).substr(8) != "00")); // the width alone makes two sides
	}
}

TEST_CASE("DeluQ DRUM: a set and a preset keep the slope, the EQ and the width", "[deluq][drum][saved]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	auto const kick = playedFromPreset("D01 KICK");
	for (auto const& [what, values] : kHeard) {
		INFO(what);
		auto const record = recordOf("03", values);
		SynthProcessor plugin;
		REQUIRE(plugin.loadDelugeXmlPreset(presetWith(record), "MINE") == Error::NONE);
		auto const asSet = saved(plugin), asPreset = plugin.exportDelugeXmlPreset();
		CHECK(recordIn(asSet) == record);
		CHECK(recordIn(asPreset) == record);
		auto const heard = played(plugin);
		CHECK((heard != kick)); // which a record that can't be read plays
		SynthProcessor again;
		load(again, asSet);
		CHECK(recordIn(saved(again)) == record);
		CHECK((played(again) == heard));
		CHECK((playedFrom(asPreset) == heard));
		// A turned knob is saved beside the record, which stays
		SynthProcessor turned, loaded;
		load(turned, asSet);
		turn(turned, 1, 0.9f);
		auto const withKnob = saved(turned);
		CHECK(recordIn(withKnob) == record);
		load(loaded, withKnob);
		auto const heardTurned = played(turned);
		CHECK((heardTurned != heard));
		CHECK((played(loaded) == heardTurned));
	}
}

// A sound is saved as the oldest version that holds it, so that the DeluQ of then still reads it.
TEST_CASE("DeluQ DRUM: a record of each version plays, and is saved as the oldest one that holds it", "[deluq][drum][saved]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	struct Version {
		std::string read, written;
	};
	auto const plain = recordOf("01", ""), click = recordOf("02", "50");
	auto const snare = playedFromPreset("D02 SNARE"), clicked = playedFrom(presetWith(click));
	CHECK((clicked != snare));
	for (auto const& [read, written] : {Version{plain, plain}, Version{recordOf("02", "00"), plain}, Version{recordOf("03", "0000404000"), plain},
	                                    Version{click, click}, Version{recordOf("03", "5000404000"), click}}) {
		INFO(read);
		SynthProcessor plugin;
		REQUIRE(plugin.loadDelugeXmlPreset(presetWith(read), "MINE") == Error::NONE);
		CHECK(recordIn(saved(plugin)) == written);
		CHECK((played(plugin) == (written == plain ? snare : clicked)));
	}
}

// What happens to a record that is newer than the plugin, as the third version was to the plugins before it.
TEST_CASE("DeluQ DRUM: a record of a version to come is saved as it came until a knob is turned", "[deluq][drum][saved]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	auto const record = recordOf("04", "000040400011");
	SynthProcessor plugin;
	REQUIRE(plugin.loadDelugeXmlPreset(presetWith(record), "MINE") == Error::NONE);
	CHECK(plugin.getLastErrorText().empty());
	CHECK(recordIn(saved(plugin)) == record);
	SynthProcessor again;
	load(again, saved(plugin));
	CHECK(recordIn(saved(again)) == record);
	CHECK(again.deluq().model.synth() == 3);
	turn(again, 1, 0.9f); // the sound is another from here on, and what couldn't be read is lost
	CHECK(recordIn(saved(again)) != record);
}

TEST_CASE("DeluQ DRUM: no memory is taken or given back while all four sound", "[deluq][drum][audio]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	SynthProcessor plugin;
	REQUIRE(plugin.loadDelugeXmlPreset(presetWith(recordOf("03", "507f2d7f7f")), "MINE") == Error::NONE);
	plugin.prepareToPlay(44100.0, 512);
	juce::AudioBuffer<float> audio(2, 512);
	juce::MidiBuffer midi;
	float loudest = 0;
	plugin.processBlock(audio, midi);
	deluge::vst::resetRtAllocViolationCounts();
	for (int block = 0; block < 200; block++) {
		audio.clear();
		midi.clear();
		if (block % 10 == 0) {
			midi.addEvent(juce::MidiMessage::noteOn(1, 48 + block / 10, juce::uint8(40 + block / 3)), block % 512);
		}
		{
			deluge::vst::RtAllocGuard const guard;
			plugin.processBlock(audio, midi);
		}
		loudest = std::max(loudest, audio.getMagnitude(0, 512));
	}
	CHECK(loudest > 0.01f);
	CHECK(deluge::vst::getRtAllocViolationCount() == 0);
	CHECK(deluge::vst::getRtDeallocViolationCount() == 0);
	plugin.releaseResources();
}
