// Put back, and the sounds a set, the host or a file brings: what is offered when a sound with something to lose is replaced, in which
// words, and that it comes back knob by knob. The first ten are the design's own (tests 1 to 10 of its section 10).
#include "deluq_test_tools.h"

using namespace deluq_test;
using deluq::Event;
using deluq::Refusal;

namespace {
struct Window {
	SynthProcessor plugin;
	deluq::Model& model = plugin.deluq().model;

	void preset(std::string const& synth, std::string const& name) { model.choosePreset(presetNamed(synth, name)); }
	void turnSome(int count, float to = 0.33f) {
		for (int i = 0; i < count; i++) {
			turn(plugin, i + 1, to + 0.05f * float(i));
		}
	}
	[[nodiscard]] std::string said() const { return wordsOf(model.event()); }
	[[nodiscard]] std::string offered() const { return model.offer() ? wordsOf(*model.offer()) : "nothing"; }
	[[nodiscard]] std::string sound() { return plugin.exportDelugeXmlPreset(); }
	[[nodiscard]] int setKnobs() const {
		int count = 0;
		for (int i = 0; i < 8; i++) {
			count += model.knob(i).set;
		}
		return count;
	}
	Refusal drop(std::string const& name, std::string const& xml) {
		auto const file = folder.getChildFile(name);
		REQUIRE(file.replaceWithText(xml));
		return model.dropFiles({file.getFullPathName()});
	}
	Window() { folder.createDirectory(); }
	~Window() { folder.deleteRecursively(); }
	juce::File const folder = juce::File::createTempFile("deluq-test"); ///< a folder of this test's own
};
constexpr int kMini = 2, kDrum = 3, kM24 = 5;

std::string stateWith(std::string const& synth, std::string const& name, int knobs) {
	Window window;
	window.preset(synth, name);
	window.turnSome(knobs);
	return saved(window.plugin);
}
/// A set's own sound: a preset with another record, under a name of its own.
std::string ownState(std::string const& synth, std::string const& preset, std::string const& name) {
	std::string state = stateWith(synth, preset, 0);
	size_t const record = state.find("hostedRecord=\"") + 14;
	state[state.find('"', record) - 1] ^= 1; // the last digit
	return state.replace(state.find(preset), preset.size(), name);
}
std::string unknownState() {
	std::string state = stateWith("DRUM", "D02 SNARE", 2);
	state.replace(state.find("\"drum\""), 6, "\"next\"");
	return state.replace(state.find("D02 SNARE"), 9, "SEVENTH");
}
std::string const kFile = "hostedControl2=\"0x20000000\" hostedControl3=\"0x30000000\" ";
/// A preset's file with two set knobs.
std::string fileWithTwo(std::string const& synth, std::string const& name) {
	std::string xml(deluq::presets()[size_t(presetNamed(synth, name))].xml);
	std::string const params = "<defaultParams";
	return xml.insert(xml.find(params) + params.size(), " " + kFile);
}
} // namespace

TEST_CASE("DeluQ Put back 1: a set's knobs count", "[deluq][putback]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	Window window;
	load(window.plugin, stateWith("DRUM", "D02 SNARE", 5));
	CHECK(window.offered() == "nothing");
	auto const before = window.sound();
	window.model.step(1);
	CHECK(window.said() == "Loaded D03 CLOSED HAT. 5 set knobs on D02 SNARE are gone.");
	CHECK(window.offered() == "Put back brings D02 SNARE with the 5 set knobs.");
	window.model.putBack();
	CHECK(window.sound() == before);
	CHECK(window.said() == "D02 SNARE is back, with the 5 set knobs.");
}

TEST_CASE("DeluQ Put back 2: it can be lost again", "[deluq][putback]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	Window window;
	window.preset("DRUM", "D02 SNARE");
	window.turnSome(3);
	auto const before = window.sound();
	for (int again = 0; again < 2; again++) {
		window.model.step(1);
		CHECK(window.said() == "Loaded D03 CLOSED HAT. 3 knobs you turned on D02 SNARE are gone.");
		CHECK(window.offered() == "Put back brings D02 SNARE with the 3 knobs you turned.");
		window.model.putBack();
		CHECK(window.said() == "D02 SNARE is back, with the 3 knobs you turned.");
		CHECK(window.offered() == "nothing");
		CHECK(window.sound() == before);
	}
}

TEST_CASE("DeluQ Put back 3: a sound that came back by its tab counts", "[deluq][putback]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	Window window;
	window.preset("DRUM", "D02 SNARE");
	window.turnSome(3);
	auto const before = window.sound();
	window.model.chooseSynth(kMini);
	CHECK(window.offered() == "nothing");
	CHECK(window.model.name() == "A01 FAT BASS");
	CHECK(window.model.lastOf(kDrum)->name == "D02 SNARE");
	window.model.chooseSynth(kDrum);
	CHECK(window.sound() == before);
	CHECK(window.offered() == "nothing");
	window.model.step(1);
	CHECK(window.offered() == "Put back brings D02 SNARE with the 3 knobs you turned.");
	window.model.putBack();
	CHECK(window.sound() == before);
}

TEST_CASE("DeluQ Put back 4: a file's own knobs don't count until one is moved", "[deluq][putback]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	Window window;
	auto const file = fileWithTwo("DRUM", "D02 SNARE");
	REQUIRE(window.drop("MINE.XML", file) == Refusal::None);
	CHECK(window.model.isFile());
	CHECK(window.setKnobs() == 2);
	window.model.step(1); // from a file the next is the first
	CHECK(window.model.name() == "D01 KICK");
	CHECK(window.offered() == "nothing");

	REQUIRE(window.drop("MINE.XML", file) == Refusal::None);
	turn(window.plugin, 1, 0.9f);
	auto const before = window.sound();
	window.model.step(-1);
	CHECK(window.model.name() == "D18 SNAP SNARE");
	CHECK(window.said() == "Loaded D18 SNAP SNARE. 1 knob you turned on MINE is gone.");
	window.model.putBack();
	CHECK(window.sound() == before);
}

TEST_CASE("DeluQ Put back 5: a set's own sound counts without a knob, one of the plugin's doesn't", "[deluq][putback]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	Window window;
	load(window.plugin, ownState("DRUM", "D02 SNARE", "MY SNARE"));
	CHECK(window.model.preset() == -1);
	auto const before = window.sound();
	window.model.step(1);
	CHECK(window.said() == "Loaded D01 KICK. The set's own MY SNARE is gone.");
	CHECK(window.offered() == "Put back brings the set's own MY SNARE.");
	window.model.putBack();
	CHECK(window.sound() == before);

	Window other;
	load(other.plugin, stateWith("DRUM", "D02 SNARE", 0));
	CHECK(other.model.preset() == presetNamed("DRUM", "D02 SNARE"));
	other.model.step(1);
	CHECK(other.model.name() == "D03 CLOSED HAT");
	CHECK(other.offered() == "nothing");
	// By its record and not by its name
	load(other.plugin, ownState("DRUM", "D02 SNARE", "D02 SNARE"));
	CHECK(other.model.preset() == -1);
	other.model.step(1);
	CHECK(other.offered() == "Put back brings the set's own D02 SNARE.");
}

TEST_CASE("DeluQ Put back 5: a preset with another filter around it is a set's own sound too", "[deluq][putback]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	Window window;
	std::ifstream in(std::string(DELUGE_VST_FIXTURES_DIR) + "/deluq_saved_drum.xml", std::ios::binary); // the trial let one turn the filter
	load(window.plugin, {std::istreambuf_iterator<char>(in), {}});
	CHECK(window.model.name() == "D02 SNARE");
	CHECK(window.model.preset() == -1);
	window.model.step(1);
	CHECK(window.said() == "Loaded D01 KICK. The set's own D02 SNARE is gone.");
}

TEST_CASE("DeluQ Put back 6: it goes to its synth, and the others stay as they were left", "[deluq][putback]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	Window window;
	window.preset("DRUM", "D02 SNARE");
	window.turnSome(3);
	auto const before = window.sound();
	window.model.step(1);
	window.model.chooseSynth(kMini);
	turn(window.plugin, 1, 0.8f);
	auto const mini = window.sound();
	CHECK(window.offered() == "Put back brings DRUM's D02 SNARE with the 3 knobs you turned.");
	window.model.putBack();
	CHECK(window.model.synth() == kDrum);
	CHECK(window.sound() == before);
	CHECK(window.offered() == "nothing");
	window.model.chooseSynth(kMini);
	CHECK(window.sound() == mini);
	CHECK(window.setKnobs() == 1);
}

TEST_CASE("DeluQ Put back 7: a file for another synth replaces that one's sound", "[deluq][putback]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	Window window;
	window.preset("MINI", "A05 SAW LEAD");
	window.turnSome(2);
	auto const mini = window.sound();
	window.model.chooseSynth(kDrum);
	turn(window.plugin, 1, 0.8f);
	auto const drum = window.sound();
	REQUIRE(window.drop("NEW.XML", std::string(deluq::presets()[size_t(presetNamed("MINI", "A03 PLUCK BASS"))].xml)) == Refusal::None);
	CHECK(window.model.synth() == kMini);
	CHECK(window.said() == "Loaded NEW. 2 knobs you turned on A05 SAW LEAD are gone.");
	window.model.chooseSynth(kDrum);
	CHECK(window.sound() == drum);
	window.model.putBack();
	CHECK(window.sound() == mini);
}

TEST_CASE("DeluQ Put back 8: a state of the host's replaces its synth's sound", "[deluq][putback]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	auto const mini = stateWith("MINI", "A02 SUB BASS", 1), drum = stateWith("DRUM", "D05 CLAP", 0);
	Window window;
	window.preset("DRUM", "D02 SNARE");
	window.turnSome(3);
	auto const before = window.sound();
	SECTION("the one that plays") {
		load(window.plugin, drum);
		CHECK(window.said() == "The host loaded D05 CLAP. 3 knobs you turned on D02 SNARE are gone.");
		load(window.plugin, stateWith("DRUM", "D06 TOM", 0)); // over an untouched one: the older offer stays
		CHECK(window.said().empty());
		CHECK(window.offered() == "Put back brings D02 SNARE with the 3 knobs you turned.");
		window.model.putBack();
		CHECK(window.sound() == before);
	}
	SECTION("over an untouched preset nothing is offered") {
		Window other;
		load(other.plugin, drum);
		load(other.plugin, mini);
		CHECK(other.offered() == "nothing");
	}
	SECTION("another synth's, left by its tab") {
		window.model.chooseSynth(kMini);
		load(window.plugin, mini);
		CHECK(window.offered() == "nothing");
		window.model.chooseSynth(kDrum);
		CHECK(window.sound() == before);
		window.model.chooseSynth(kMini);
		load(window.plugin, drum);
		CHECK(window.said() == "The host loaded D05 CLAP. 3 knobs you turned on D02 SNARE are gone.");
		window.model.putBack();
		CHECK(window.sound() == before);
	}
	SECTION("the state it has already loses nothing") {
		load(window.plugin, saved(window.plugin));
		CHECK(window.offered() == "nothing");
		CHECK(window.sound() == before);
	}
}

TEST_CASE("DeluQ Put back 9: a sound this version can't play is kept, to the byte", "[deluq][putback][saved]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	Window window;
	auto const state = unknownState();
	load(window.plugin, state);
	CHECK(window.model.synth() == -1);
	CHECK(window.model.name() == "Unknown sound");
	CHECK(window.plugin.getParameters()[0]->getCurrentValueAsText() == "--");
	CHECK(saved(window.plugin) == state);
	auto const silence = played(window.plugin);
	CHECK(std::ranges::all_of(silence, [](float sample) { return sample == 0.0f; }));
	window.model.step(1); // does nothing until a synth is chosen
	CHECK(window.model.synth() == -1);

	window.model.chooseSynth(0);
	CHECK(window.said() == "Now T17 SOUNDTRACK. Saving the set now drops its own sound; Put back brings it.");
	CHECK(window.offered() == "Saving the set now drops its own sound. Put back brings it.");
	CHECK(saved(window.plugin) != state);
	turn(window.plugin, 1, 0.8f);
	window.model.step(1);
	CHECK(window.offered() == "Put back brings T17 SOUNDTRACK with the 1 knob you turned."); // the newer one
	auto const fm = window.sound();
	CHECK(window.model.setsOwnIsAside());
	window.model.bringSetsOwn();
	CHECK_FALSE(window.model.setsOwnIsAside());
	CHECK(window.model.synth() == -1);
	CHECK(saved(window.plugin) == state);
	window.model.chooseSynth(0);
	CHECK(window.sound() == fm);
	window.model.putBack(); // and by the button
	CHECK(saved(window.plugin) == state);
	auto const other = std::regex_replace(state, std::regex("SEVENTH"), "EIGHTH");
	window.model.chooseSynth(0);
	load(window.plugin, other); // another such sound takes its place
	CHECK(saved(window.plugin) == other);
	CHECK_FALSE(window.model.setsOwnIsAside());
	window.model.setWindowWidth(1440);
	auto const larger = saved(window.plugin);
	CHECK(std::regex_replace(larger, std::regex(" windowWidth=\"1440\""), "") == other);
}

TEST_CASE("DeluQ Put back 10: another model on M24", "[deluq][putback][m24]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	Window window;
	window.preset("M24", "M02 SOFT BRASS");
	auto const to = [&](std::string const& name) {
		auto const map = window.model.asked().map();
		auto const at = std::ranges::find(map, name, &deluq::Place::name);
		REQUIRE(at != map.end());
		turn(window.plugin, 0, window.model.asked().mapValue(int(at - map.begin())));
	};
	REQUIRE(window.model.knob(0).text == "FILTER");
	window.turnSome(3);
	auto const before = window.sound();
	to("DUO");
	CHECK(window.said() == "Now DUO. 3 knobs you turned on FILTER went back to DUO's own.");
	CHECK(window.offered() == "Put back brings M02 SOFT BRASS on FILTER with the 3 knobs you turned.");
	to("FOLD");
	CHECK(window.said().empty());
	CHECK(window.offered() == "Put back brings M02 SOFT BRASS on FILTER with the 3 knobs you turned.");
	window.model.putBack();
	CHECK(window.sound() == before);
	CHECK(window.setKnobs() == 3);
	CHECK(window.said() == "M02 SOFT BRASS on FILTER is back. Put back now brings FOLD.");
	window.model.putBack();
	CHECK(window.model.knob(0).text == "FOLD");
}

// ---- the rest of the rules

TEST_CASE("DeluQ Put back: pressed, the two sounds change places", "[deluq][putback]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	Window window;
	window.preset("DRUM", "D02 SNARE");
	window.turnSome(3);
	auto const snare = window.sound();
	window.model.step(1);
	turn(window.plugin, 1, 0.9f);
	auto const hat = window.sound();
	window.model.putBack();
	CHECK(window.sound() == snare);
	CHECK(window.said() == "D02 SNARE is back. Put back now brings D03 CLOSED HAT.");
	window.model.putBack();
	CHECK(window.sound() == hat);
}

TEST_CASE("DeluQ Put back: what is around a sound comes back with it", "[deluq][putback]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	Window window;
	auto const quieter = std::regex_replace(stateWith("DRUM", "D02 SNARE", 3), std::regex("outputTrimDb=\"[^\"]*\""), "outputTrimDb=\"-6\"");
	load(window.plugin, quieter);
	auto const before = saved(window.plugin);
	auto const heard = played(window.plugin);
	load(window.plugin, stateWith("DRUM", "D05 CLAP", 0));
	window.model.putBack();
	CHECK(saved(window.plugin) == before);
	CHECK(played(window.plugin) == heard);
}

TEST_CASE("DeluQ Put back: the preset that plays, chosen again, is loaded afresh", "[deluq][putback]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	Window window;
	window.preset("DRUM", "D02 SNARE");
	window.turnSome(3);
	window.preset("DRUM", "D02 SNARE");
	CHECK(window.setKnobs() == 0);
	CHECK(window.said() == "Loaded D02 SNARE again. The 3 knobs you turned are gone.");
}

TEST_CASE("DeluQ Put back: one knob of the host's makes them set ones", "[deluq][putback]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	Window window;
	window.preset("DRUM", "D02 SNARE");
	window.turnSome(2);
	automate(window.plugin, 6, 0.9f);
	window.model.step(1);
	CHECK(window.said() == "Loaded D03 CLOSED HAT. 3 set knobs on D02 SNARE are gone.");
	window.preset("DRUM", "D02 SNARE");
	window.turnSome(2);
	window.model.letGo(1);
	window.model.letGo(2);
	window.model.step(1);
	CHECK(window.said().empty()); // a knob let go of is nothing to lose
}

TEST_CASE("DeluQ Put back: a file's own knobs count once the sound has come back by its tab", "[deluq][putback]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	Window window;
	REQUIRE(window.drop("MINE.XML", fileWithTwo("DRUM", "D02 SNARE")) == Refusal::None);
	window.model.chooseSynth(kMini);
	window.model.chooseSynth(kDrum);
	window.model.step(1);
	CHECK(window.said() == "Loaded D01 KICK. 2 set knobs on MINE are gone.");
}

TEST_CASE("DeluQ: a synth starts with its first preset, and goes round", "[deluq][model]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	Window window;
	std::vector<std::string> first;
	for (int synth : {1, 2, 3, 4, 5, 0}) {
		window.model.chooseSynth(synth);
		CHECK(window.model.synth() == synth);
		first.push_back(window.model.name());
	}
	CHECK(first == std::vector<std::string>{"A01 SAW LINE", "A01 FAT BASS", "D01 KICK", "R01 KICK", "M01 RUBBER BASS", "T17 SOUNDTRACK"});
	window.model.chooseSynth(kM24);
	window.model.step(-1);
	CHECK(window.model.name() == "M32 CLOSED HAT");
	window.model.step(1);
	CHECK(window.model.name() == "M01 RUBBER BASS");
}

TEST_CASE("DeluQ: why a file isn't taken, and what plays goes on", "[deluq][model]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	Window window;
	window.preset("FM1-8P", "T10 ORGAN 2");
	window.turnSome(2);
	auto const before = window.sound();
	std::ifstream in(std::string(DELUGE_VST_FIXTURES_DIR) + "/fm_bass.xml", std::ios::binary);
	std::string const deluges{std::istreambuf_iterator<char>(in), {}};
	std::string const acid(deluq::presets()[size_t(presetNamed("303", "A02 ACID"))].xml);
	CHECK(window.drop("PIANO 9.XML", deluges) == Refusal::NotOurs);
	CHECK(window.said() == "PIANO 9.XML isn't a preset for these six synths. T10 ORGAN 2 is still playing.");
	CHECK(window.drop("PIANO 9.XML", std::regex_replace(acid, std::regex("\"303\""), "\"next\"")) == Refusal::NotOurs); // a later DeluQ's
	for (std::string const& text : {std::string("a letter"), std::string(), acid.substr(0, acid.size() / 2), std::string("<song><x/></song>")}) {
		INFO(text.substr(0, 20));
		CHECK(window.drop("PIANO 9.XML", text) == Refusal::Unreadable);
		CHECK(window.said() == "PIANO 9.XML can't be read as a preset. T10 ORGAN 2 is still playing.");
	}
	CHECK(window.model.loadFile(window.folder.getChildFile("GONE.XML")) == Refusal::Unopened);
	CHECK(window.said() == "GONE.XML can't be opened. T10 ORGAN 2 is still playing.");
	CHECK(window.model.dropFiles({"a.xml", "b.xml"}) == Refusal::Several);
	CHECK(window.said() == "Drop one file at a time. T10 ORGAN 2 is still playing.");
	CHECK(window.sound() == before);
	window.model.closeRefusal();
	CHECK(window.said().empty());
	(void)window.model.dropFiles({});
	window.model.step(1);
	CHECK(window.model.event().kind != Event::Kind::Refused);
}

TEST_CASE("DeluQ: names in its sentences are cut", "[deluq][model]") {
	using deluq::cutFile;
	using deluq::cutName;
	CHECK(cutName("CHRIS'S SLOW TUNED WIND", 20) == "CHRIS'S SLOW TUNED\xe2\x80\xa6");
	CHECK(cutName("D02 SNARE", 20) == "D02 SNARE");
	CHECK(cutFile("LIVE AT THE BARN TAKE 12.XML", 20) == "LIVE AT THE\xe2\x80\xa6 12.XML");
	Event event{.kind = Event::Kind::Loaded, .name = "CHRIS'S SLOW TUNED WIND", .other = "LIVE AT THE BARN TAKE 12", .loss = {.knobs = 3, .turned = true}};
	CHECK(wordsOf(event) == "Loaded CHRIS'S SLOW TUNED\xe2\x80\xa6 3 knobs you turned on LIVE AT THE BARN TA\xe2\x80\xa6 are gone.");
}

TEST_CASE("DeluQ: a set has the window's size, unless it is the first one", "[deluq][model][saved]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	Window window;
	CHECK(saved(window.plugin).find("windowWidth") == std::string::npos);
	window.model.setWindowWidth(1080);
	Window other;
	load(other.plugin, saved(window.plugin));
	CHECK(other.model.windowWidth() == 1080);
}

TEST_CASE("DeluQ: a sound of the plugin's is a preset file", "[deluq][model]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	Window window;
	window.preset("303", "A02 ACID");
	window.turnSome(2);
	auto const xml = juce::parseXML(juce::String(window.sound()));
	REQUIRE(xml != nullptr);
	CHECK(xml->getTagName() == "sound");
	CHECK(xml->getStringAttribute("hostedEngine") == "303");
	auto const* const params = xml->getChildByName("defaultParams");
	REQUIRE(params != nullptr);
	CHECK(params->hasAttribute("hostedControl2"));
	CHECK_FALSE(params->hasAttribute("hostedControl1"));
}
