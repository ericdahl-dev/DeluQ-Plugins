// DeluQ's window, as built: what it draws in each state, that every text fits and can be read, the mouse, the keyboard, the strip's words
// and what a screen reader is told. DELUQ_PICTURES=<folder> writes a picture of each state, at 1x and 2x, at 100 % and
// at the 125 % that the window first opens at, under the design's own names.
#include "DeluqEditor.h"
#include "deluq_test_tools.h"
#include <map>
#include <set>

using namespace deluq_test;
using namespace deluq;
using ButtonKind = FrameButton::Kind;
using Key = juce::KeyPress;

namespace {
constexpr int kFm = 0, kMini = 2, kDrum = 3, kM24 = 5;

struct Shop { // the plugin with its window open
	explicit Shop(std::string const& synth = "FM1-8P", std::string const& name = "T17 SOUNDTRACK") {
		model.choosePreset(presetNamed(synth, name));
		editor = std::make_unique<DeluqEditor>(plugin);
		editor->setSize(720, 360);
	}
	SynthProcessor plugin;
	Model& model = plugin.deluq().model;
	std::unique_ptr<DeluqEditor> editor;
	Window& window() { return editor->window(); }
	Control& control(int knob) { return window().control(knob); }
	FrameButton& button(ButtonKind kind, int synth = -1) { return window().button(kind, synth); }

	void turnTo(int knob, float place) {
		turn(plugin, knob, place);
		window().refresh();
	}
	void loadState(std::string const& state) {
		load(plugin, state);
		window().refresh();
	}
	[[nodiscard]] std::string says() { return window().says().text.toStdString(); }
	bool key(int code, int mods = 0, juce::juce_wchar letter = 0) {
		bool const used = window().keyPressed(Key(code, juce::ModifierKeys(mods), letter));
		window().refresh();
		return used;
	}
	void focusOn(Part& part) {
		for (int i = 0; i < 40 && window().focused() != &part; i++) {
			key(Key::tabKey);
		}
		REQUIRE(window().focused() == &part);
	}

	/// The texts of the window as they are drawn.
	std::vector<DrawnText> texts() {
		TextNotes notes;
		(void)picture(1);
		return notes.all;
	}
	juce::Image picture(float scale) { return editor->createComponentSnapshot(editor->getLocalBounds(), true, scale); }
};

/// The mouse on one control, in the window's units from the middle of its column.
struct Mouse {
	Shop& shop;
	Control& control;
	juce::Point<float> down = {};
	juce::ModifierKeys mods = juce::ModifierKeys::leftButtonModifier;
	bool dragged = false;

	juce::MouseEvent event(juce::Point<float> at, int clicks = 1) {
		auto const now = juce::Time::getCurrentTime();
		return {juce::Desktop::getInstance().getMainMouseSource(), at, mods, 0, 0, 0, 0, 0, &control, &control, now, down, now, clicks, dragged};
	}
	juce::Point<float> at(float dx, float y) const { return {middleOf(control.knob) + dx - float(control.getX()), y - kRail}; }
	void press(float dx, float y) {
		mods = juce::ModifierKeys::leftButtonModifier;
		down = at(dx, y);
		dragged = false;
		control.mouseDown(event(down));
	}
	void dragUp(float by) {
		dragged = true;
		control.mouseDrag(event(down.translated(0, -by)));
	}
	void release(float by = 0, int clicks = 1) {
		control.mouseUp(event(down.translated(0, -by), clicks));
		shop.window().refresh();
	}
	void click(float dx, float y) {
		press(dx, y);
		release();
	}
	void wheel(float notches) {
		mods = {};
		control.mouseWheelMove(event(at(0, 160)), {0, notches, false, false, false});
		shop.window().refresh();
	}
};

std::string stateOf(std::string const& synth, std::string const& name, int knobs) {
	SynthProcessor plugin;
	plugin.deluq().model.choosePreset(presetNamed(synth, name));
	for (int i = 0; i < knobs; i++) {
		turn(plugin, i + 1, 0.4f);
	}
	return saved(plugin);
}
std::string unknownState() {
	std::string state = stateOf("DRUM", "D02 SNARE", 0);
	return state.replace(state.find("\"drum\""), 6, "\"next\"");
}
int modelNamed(Shop& shop, std::string const& name) {
	auto const map = shop.model.asked().map();
	auto const at = std::ranges::find(map, name, &Place::name);
	REQUIRE(at != map.end());
	return int(at - map.begin());
}
float step(int of127) {
	return float(of127) / 127;
}
void loadFileNamed(Shop& shop, std::string const& name, std::string const& xml) {
	auto const folder = juce::File::createTempFile("deluq-window");
	REQUIRE(folder.createDirectory());
	auto const file = folder.getChildFile(name);
	REQUIRE(file.replaceWithText(xml));
	(void)shop.model.dropFiles({file.getFullPathName()});
	folder.deleteRecursively();
	shop.window().refresh();
}
std::string fixtureOfDeluge() {
	std::ifstream in(std::string(DELUGE_VST_FIXTURES_DIR) + "/fm_bass.xml", std::ios::binary);
	return {std::istreambuf_iterator<char>(in), {}};
}
std::string xmlOf(std::string const& synth, std::string const& name) {
	return std::string(presets()[size_t(presetNamed(synth, name))].xml);
}

/// The states that the design draws, by the names of its pictures.
using State = std::function<void(Shop&)>;
struct Drawn {
	char const *synth, *preset;
	State state;
};
std::map<std::string, Drawn> const& states() {
	auto const nothing = [](Shop&) {};
	auto const drag = [](Shop& shop, int knob, float to) {
		static std::unique_ptr<Mouse> mouse;
		mouse = std::make_unique<Mouse>(shop, shop.control(knob));
		mouse->press(0, 169);
		mouse->dragUp((to - shop.control(knob).shown().place) * 200);
	};
	auto const threeOnSnare = [](Shop& shop) {
		shop.turnTo(0, step(57));
		shop.turnTo(5, step(90));
		shop.turnTo(7, step(92));
	};
	static std::map<std::string, Drawn> const all{
	    {"fm1-8p", {"FM1-8P", "T17 SOUNDTRACK", nothing}},
	    {"303", {"303", "A02 ACID", nothing}},
	    {"mini", {"MINI", "A01 FAT BASS", nothing}},
	    {"drum", {"DRUM", "D01 KICK", nothing}},
	    {"rxl", {"RXL", "R04 OPEN HAT", nothing}},
	    {"m24", {"M24", "M02 SOFT BRASS", nothing}},
	    {"fm1-8p-turned", {"FM1-8P", "T17 SOUNDTRACK", [=](Shop& shop) {
		      shop.turnTo(1, step(58));
		      shop.turnTo(2, step(40));
		      shop.turnTo(7, placeOfCell(3, 4));
		      automate(shop.plugin, 5, shop.control(5).shown().place + .01f);
		      shop.window().hover(&shop.control(0));
		      drag(shop, 0, step(92));
	      }}},
	    {"303-turned", {"303", "A02 ACID", [=](Shop& shop) {
		      automate(shop.plugin, 0, step(96));
		      shop.turnTo(5, step(60));
		      shop.turnTo(7, placeOfCell(1, 2));
		      shop.turnTo(3, step(20));
		      shop.focusOn(shop.control(3));
	      }}},
	    {"mini-idle", {"MINI", "A08 WHISTLE", [=](Shop& shop) {
		      shop.turnTo(0, step(88));
		      shop.window().hover(&shop.control(3));
	      }}},
	    {"drum-idle", {"DRUM", "D02 SNARE", [=](Shop& shop) {
		      threeOnSnare(shop);
		      shop.button(ButtonKind::Next).press();
	      }}},
	    {"drum-turned", {"DRUM", "D02 SNARE", [=](Shop& shop) {
		      shop.turnTo(5, step(90));
		      shop.turnTo(7, step(92));
		      shop.window().hover(&shop.control(0));
		      drag(shop, 0, step(57));
	      }}},
	    {"rxl-turned", {"RXL", "R05 FM TOM", [=](Shop& shop) {
		      shop.turnTo(0, step(50));
		      shop.turnTo(6, step(60));
		      shop.turnTo(3, step(100));
		      shop.window().hover(&shop.control(6));
	      }}},
	    {"m24-model-changed", {"M24", "M02 SOFT BRASS", [](Shop& shop) {
		      for (int i = 1; i < 4; i++) {
			      shop.turnTo(i, .5f);
		      }
		      shop.window().moveModel(modelNamed(shop, "DUO"));
		      shop.window().settle();
	      }}},
	    {"m24-model-menu", {"M24", "M27 SAW SWARM", [](Shop& shop) {
		      shop.window().overlay().open(Overlay::Kind::Map, false);
		      shop.window().overlay().setHot(modelNamed(shop, "NOISE"));
	      }}},
	    {"preset-menu", {"M24", "M17 OCTAVE STRINGS", [](Shop& shop) {
		      shop.focusOn(shop.button(ButtonKind::Preset));
		      shop.key(Key::returnKey);
		      shop.key(Key::downKey);
	      }}},
	    {"303-accent", {"303", "A02 ACID", [](Shop& shop) { shop.window().hover(&shop.control(4)); }}},
	    {"help-beside-put-back", {"DRUM", "D02 SNARE", [=](Shop& shop) {
		      threeOnSnare(shop);
		      shop.button(ButtonKind::Next).press();
		      shop.turnTo(5, step(70));
		      shop.window().hover(&shop.control(5));
	      }}},
	    {"put-back-pressed", {"DRUM", "D02 SNARE", [=](Shop& shop) {
		      threeOnSnare(shop);
		      shop.button(ButtonKind::Next).press();
		      shop.turnTo(5, step(70));
		      shop.button(ButtonKind::PutBack).press();
	      }}},
	    {"put-back-at-rest", {"DRUM", "D02 SNARE", [=](Shop& shop) {
		      threeOnSnare(shop);
		      shop.button(ButtonKind::Next).press();
		      shop.button(ButtonKind::Next).press();
	      }}},
	    {"put-back-done", {"DRUM", "D02 SNARE", [=](Shop& shop) {
		      threeOnSnare(shop);
		      shop.button(ButtonKind::Next).press();
		      shop.button(ButtonKind::PutBack).press();
	      }}},
	    {"set-sound-list", {"FM1-8P", "T17 SOUNDTRACK", [](Shop& shop) {
		      shop.loadState(unknownState());
		      shop.button(ButtonKind::Tab, 0).press();
		      shop.window().overlay().open(Overlay::Kind::Presets, false);
		      shop.window().overlay().setHot(0);
	      }}},
	    {"size-menu", {"FM1-8P", "T17 SOUNDTRACK", [](Shop& shop) {
		      shop.window().fits = [](int size) { return size < 175; };
		      shop.focusOn(shop.button(ButtonKind::Size));
		      shop.key(Key::spaceKey);
		      shop.key(Key::downKey);
	      }}},
	    {"refused", {"FM1-8P", "T10 ORGAN 2", [](Shop& shop) { loadFileNamed(shop, "PIANO 9.XML", fixtureOfDeluge()); }}},
	    {"refused-focus", {"FM1-8P", "T10 ORGAN 2", [](Shop& shop) {
		      loadFileNamed(shop, "PIANO 9.XML", fixtureOfDeluge());
		      shop.focusOn(shop.button(ButtonKind::Cross));
	      }}},
	    {"file-over-window", {"MINI", "A05 SAW LEAD", [](Shop& shop) { shop.window().fileDragEnter({"/somewhere/MY LEAD.XML"}, 0, 0); }}},
	    {"longest", {"M24", "M28 TUNED WIND", [](Shop& shop) {
		      loadFileNamed(shop, "CHRIS'S SLOW TUNED WIND.XML", xmlOf("M24", "M28 TUNED WIND"));
		      shop.turnTo(4, 0);
		      shop.turnTo(5, 1);
		      automate(shop.plugin, 1, .78f);
		      loadFileNamed(shop, "LIVE AT THE BARN TAKE 12.XML", "no preset");
	      }}},
	    {"longest-put-back", {"M24", "M28 TUNED WIND", [](Shop& shop) {
		      loadFileNamed(shop, "LIVE AT THE BARN TAKE 12.XML", xmlOf("M24", "M28 TUNED WIND"));
		      for (int i = 1; i < 4; i++) {
			      shop.turnTo(i, .5f);
		      }
		      loadFileNamed(shop, "CHRIS'S SLOW TUNED WIND.XML", xmlOf("M24", "M28 TUNED WIND"));
	      }}},
	    {"model-hover", {"M24", "M02 SOFT BRASS", [](Shop& shop) { shop.window().hover(&shop.control(0)); }}},
	    {"synth-tab-focus", {"MINI", "A05 SAW LEAD", [](Shop& shop) {
		      shop.button(ButtonKind::Tab, 4).press();
		      shop.model.choosePreset(presetNamed("RXL", "R06 COWBELL"));
		      shop.window().refresh();
		      shop.focusOn(shop.button(ButtonKind::Tab, 4));
		      shop.key(Key::leftKey);
		      shop.key(Key::leftKey);
	      }}},
	    {"focus-on-light-tab", {"M24", "M02 SOFT BRASS", [](Shop& shop) { shop.focusOn(shop.button(ButtonKind::Tab, kM24)); }}},
	    {"focus-on-light-put-back", {"M24", "M02 SOFT BRASS", [](Shop& shop) {
		      for (int i = 1; i < 4; i++) {
			      shop.turnTo(i, .5f);
		      }
		      shop.focusOn(shop.button(ButtonKind::About));
		      shop.window().moveModel(modelNamed(shop, "DUO"));
		      shop.window().settle();
		      shop.focusOn(shop.button(ButtonKind::PutBack));
	      }}},
	    {"about", {"RXL", "R01 KICK", [](Shop& shop) { shop.window().overlay().open(Overlay::Kind::About, false); }}},
	    {"unknown", {"FM1-8P", "T17 SOUNDTRACK", [](Shop& shop) { shop.loadState(unknownState()); }}},
	    {"unknown-put-aside", {"FM1-8P", "T17 SOUNDTRACK", [](Shop& shop) {
		      shop.loadState(unknownState());
		      shop.button(ButtonKind::Tab, 0).press();
	      }}},
	};
	return all;
}
std::string const kNothingElse = "Drop a DeluQ preset on this window to load it.";
} // namespace

TEST_CASE("DeluQ window: every state that the design draws has its words", "[deluq][window]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	std::map<std::string, std::string> const words{
	    {"fm1-8p", kNothingElse},
	    {"rxl", "RXL plays modified drum voices. See the manual."},
	    {"m24", "Saw or square through a filter."},
	    {"fm1-8p-turned", "Cutoff (Knob 1). The preset has 442 Hz: double-click for that."},
	    {"303-turned", "Decay (Knob 4). The preset has 413 ms: press Delete for that."},
	    {"mini-idle", "Attack (Knob 4) changes nothing with the sound as it is now."},
	    {"drum-idle", "Loaded D03 CLOSED HAT. 3 knobs you turned on D02 SNARE are gone."},
	    {"drum-turned", "Pitch (Knob 1). The preset has 185 Hz: double-click for that."},
	    {"rxl-turned", "FM (Knob 7). The preset has 85 %: double-click for that."},
	    {"m24-model-changed", "Now DUO. 3 knobs you turned on FILTER went back to DUO's own."},
	    {"m24-model-menu", "NOISE: noise you can play in tune. Knobs you turned take the new model's own values."},
	    {"preset-menu", "Return loads M18 HOUSE STAB. Escape closes the list."},
	    {"303-accent", "Accent (Knob 5). For notes of velocity 100 and up. This is the preset's own value."},
	    {"help-beside-put-back", "Noise decay (Knob 6). The preset has 22 ms: double-click for that."},
	    {"put-back-pressed", "D02 SNARE is back. Put back now brings D03 CLOSED HAT."},
	    {"put-back-at-rest", "Put back brings D02 SNARE with the 3 knobs you turned."},
	    {"put-back-done", "D02 SNARE is back, with the 3 knobs you turned."},
	    {"set-sound-list", "Click for the set's own sound. This version can't play it, but saves it with the set."},
	    {"size-menu", "Return makes the window 125 %. Escape closes the list."},
	    {"refused", "PIANO 9.XML isn't a preset for these six synths. T10 ORGAN 2 is still playing."},
	    {"file-over-window", "Let go to load MY LEAD.XML."},
	    {"longest", "LIVE AT THE\xe2\x80\xa6 12.XML can't be read as a preset. CHRIS'S SLOW TUNED\xe2\x80\xa6 is still playing."},
	    {"longest-put-back", "Loaded CHRIS'S SLOW TUNED\xe2\x80\xa6 3 knobs you turned on LIVE AT THE BARN TA\xe2\x80\xa6 are gone."},
	    {"model-hover", "Model (Knob 1). Saw or square through a filter. Click for the map of all 21."},
	    {"synth-tab-focus", "MINI. Until you close the set it comes back as you left it, with A05 SAW LEAD."},
	    {"focus-on-light-tab", "M24. This is the synth that plays."},
	    {"focus-on-light-put-back", "Put back brings M02 SOFT BRASS on FILTER with the 3 knobs you turned."},
	    {"about", "RXL plays modified drum voices. See the manual."},
	    {"unknown", kNothingElse},
	    {"unknown-put-aside", "Now T17 SOUNDTRACK. Saving the set now drops its own sound; Put back brings it."},
	};
	char const* const folder = std::getenv("DELUQ_PICTURES");
	for (auto const& [name, drawn] : states()) {
		INFO(name);
		Clock clock;
		Shop shop(drawn.synth, drawn.preset);
		drawn.state(shop);
		if (auto const at = words.find(name); at != words.end()) {
			CHECK(shop.says() == at->second);
		}
		if (folder != nullptr) {
			for (int const percent : {100, 125}) { // 125: the size it first opens at
				shop.editor->setSize(720 * percent / 100, 360 * percent / 100);
				for (int const scale : {1, 2}) {
					auto const size = juce::String(scale) + "x" + (percent == 100 ? juce::String() : "-" + juce::String(percent));
					auto const file = juce::File(folder).getChildFile(size).getChildFile(juce::String(name) + ".png");
					REQUIRE(file.getParentDirectory().createDirectory());
					file.deleteFile();
					juce::FileOutputStream out(file);
					REQUIRE(juce::PNGImageFormat().writeImageToStream(shop.picture(float(scale)), out));
				}
			}

		}
	}
}

TEST_CASE("DeluQ window: every text fits, can be read, and lies over no other", "[deluq][window]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	auto const check = [](Shop& shop, std::string const& what) {
		auto const all = shop.texts();
		REQUIRE(all.size() > 8);
		if (shop.window().overlay().kind() == Overlay::Kind::About) {
			CHECK(std::ranges::count(all, juce::String("Version " DELUQ_VERSION), &DrawnText::text) == 1);
		}
		int const synth = shop.model.synth();
		for (auto const& text : all) {
			for (auto const letter : text.text) { // else it would be drawn with whatever font the computer has
				INFO(what << ": '" << text.text << "', " << int(letter));
				CHECK((letter == ' ' || font(text.type, 14).getTypefacePtr()->getNominalGlyphForCodepoint(letter).has_value()));
			}
			INFO(what << ": '" << text.text << "' is " << text.box.getWidth() << " wide, room " << text.room);
			CHECK((text.room == 0 || text.box.getWidth() <= text.room + .1f));
			CHECK(text.size >= 12);
			CHECK(contrast(text.color, text.on) >= 4.5f);
			if (synth >= 0 && (text.on == lookOf(synth).top || text.on == lookOf(synth).bottom)) {
				CHECK(contrast(text.color, lookOf(synth).top) >= 4.5f);
				CHECK(contrast(text.color, lookOf(synth).bottom) >= 4.5f);
			}
		}
		if (shop.window().overlay().kind() == Overlay::Kind::None) {
			for (size_t i = 0; i < all.size(); i++) {
				for (size_t j = 0; j < i; j++) {
					auto const a = all[i].box.withTrimmedTop(all[i].box.getHeight() * .25f).withTrimmedBottom(all[i].box.getHeight() * .2f);
					auto const b = all[j].box.withTrimmedTop(all[j].box.getHeight() * .25f).withTrimmedBottom(all[j].box.getHeight() * .2f);
					INFO(what << ": '" << all[i].text << "' over '" << all[j].text << "'");
					CHECK_FALSE(a.intersects(b));
				}
			}
		}
	};
	for (auto const& [name, drawn] : states()) {
		Clock clock;
		Shop shop(drawn.synth, drawn.preset);
		drawn.state(shop);
		check(shop, name);
	}
	Shop shop;
	for (int i = 0; i < int(presets().size()); i++) {
		shop.model.choosePreset(i);
		shop.window().refresh();
		check(shop, presets()[size_t(i)].name);
	}
	shop.model.choosePreset(presetNamed("M24", "M01 RUBBER BASS"));
	for (int model = 0; model < 21; model++) {
		shop.window().moveModel(model);
		shop.window().settle();
		check(shop, "model " + std::to_string(model));
	}
}

TEST_CASE("DeluQ window: every value there can be fits its column", "[deluq][window]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	Shop shop;
	std::set<std::string> texts, names;
	auto const sweep = [&] {
		for (int knob = 0; knob < kKnobs; knob++) {
			auto const shown = shop.model.knob(knob);
			names.insert(shown.name);
			for (int i = 0; i <= 128 && !(knob == 0 && shop.model.synth() == kM24); i++) {
				auto const text = shop.model.asked().knobText(knob, float(i) / 128).toStdString();
				texts.insert(text.substr(std::min(text.size(), shown.name.size() + 1)));
			}
		}
	};
	for (int synth = 0; synth < kSynths; synth++) {
		auto const [first, count] = presetsOf(synth);
		for (int i = 0; i < count; i++) {
			shop.model.choosePreset(first + i);
			sweep();
		}
	}
	for (int model = 0; model < 21; model++) {
		shop.window().moveModel(model);
		shop.window().settle();
		sweep();
	}
	CHECK(texts.size() > 1500);
	auto const large = font(Type::Bold, 19);
	for (auto const& text : texts) {
		if (std::ranges::count(text, ':') != 2) {
			INFO(text);
			CHECK(widthOf(utf8(text), large) <= 86);
		}
	}
	for (auto const type : {Type::Saira, Type::SemiBold, Type::Jost, Type::Bold, Type::Chakra}) {
		for (auto const& name : names) {
			INFO(name);
			CHECK(widthOf(utf8(name), font(type, 13.5f)) <= 80);
		}
	}
	for (auto const& preset : presets()) {
		INFO(preset.name);
		CHECK(fitted(utf8(preset.name), font(Type::SemiBold, 16), 133) == utf8(preset.name));
	}
}

TEST_CASE("DeluQ window: every sentence about two long names fits the strip", "[deluq][window]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	Shop shop("DRUM", "D02 SNARE");
	std::string const longer = "WWWWWWWW MMMMMMMM WWWWWWWW", file = "WWWWWWWW MMMMMMMM WWWW 12.XML";
	auto const its = font(Type::SemiBold, 13.5f);
	auto const fits = [&](float width) {
		INFO(shop.says());
		CHECK(widthOf(shop.window().says().text, its) <= width);
	};
	for (int round = 0; round < 2; round++) {
		loadFileNamed(shop, longer + ".XML", xmlOf("DRUM", "D02 SNARE"));
		fits(530);
		for (int i = 0; i < 8; i++) {
			shop.turnTo(i, .4f);
		}
		fits(530);
	}
	shop.button(ButtonKind::PutBack).press();
	fits(530);
	loadFileNamed(shop, file, "nothing");
	fits(648);
	shop.button(ButtonKind::Cross).press();
	fits(530);
	shop.button(ButtonKind::Tab, kMini).press();
	for (int synth = 0; synth < kSynths; synth++) {
		shop.window().hover(&shop.button(ButtonKind::Tab, synth));
		fits(530);
	}
	shop.window().fileDragEnter({"/a/" + juce::String(file)}, 0, 0);
	fits(612);
	shop.window().fileDragExit({});
	Shop m24("M24", "M02 SOFT BRASS");
	for (bool const offered : {false, true}) {
		for (int model = 0; model < 21; model++) {
			for (int i = 1; i < 8 && offered; i++) {
				m24.turnTo(i, .4f);
			}
			m24.window().moveModel(model);
			m24.window().settle();
			INFO(m24.says());
			CHECK(widthOf(m24.window().says().text, its) <= (m24.window().hasPutBack() ? 530 : 612));
			m24.window().hover(&m24.control(0));
			CHECK(widthOf(m24.window().says().text, its) <= (m24.window().hasPutBack() ? 530 : 612));
			m24.window().unhover(&m24.control(0));
			m24.window().overlay().open(Overlay::Kind::Map, false);
			m24.window().overlay().setHot(model);
			CHECK(widthOf(m24.window().says().text, its) <= 612);
			m24.window().overlay().close();
		}
	}
}

TEST_CASE("DeluQ window: what must be seen has its contrast", "[deluq][window]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	for (int synth = 0; synth < kSynths; synth++) {
		INFO(synthName(synth));
		auto const& look = lookOf(synth);
		for (Colour const panel : {look.top, look.bottom}) {
			CHECK(contrast(look.ink, panel) >= 7); // the line of the focus
			CHECK(contrast(look.mark, panel) >= 3);
			CHECK(contrast(look.band, panel) >= 3);
			for (Colour const accent : look.accents) {
				CHECK(contrast(accent, panel) >= 3);
			}
		}
		CHECK(contrast(look.band, look.track) >= 3);
		if (look.hasStrip()) {
			CHECK(contrast(look.inner, look.strip) >= 3);
			CHECK(contrast(look.stripInk, look.strip) >= 4.5f);
			CHECK(contrast(look.stripDim, look.strip) >= 4.5f);
		}
	}
}

TEST_CASE("DeluQ window: no maker and no other product is named in it", "[deluq][window]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	std::set<std::string> all;
	auto const note = [&](juce::String const& text) { all.insert(text.toLowerCase().toStdString()); };
	for (auto const& [name, drawn] : states()) {
		Clock clock;
		Shop shop(drawn.synth, drawn.preset);
		drawn.state(shop);
		for (auto const& text : shop.texts()) {
			note(text.text);
		}
		for (auto* const part : shop.window().stops()) {
			note(part->spoken());
			note(part->help({}));
			note(part->help({.keys = true}));
		}
		for (int i = 0; i < kSynths; i++) {
			note(shop.button(ButtonKind::Tab, i).help({}));
		}
	}
	CHECK(all.size() > 200);
	for (auto const& text : all) {
		for (char const* const maker : {"roland", "moog", "korg", "yamaha", "jx-8p", "tb-303", "mutable", "gillet", "plaits", "erica", "lxr", "sonic potions",
		                                "synthstrom", "deluge", "ableton", "open303", "steinberg"}) {
			INFO(text);
			CHECK(text.find(maker) == std::string::npos);
		}
	}
}

// ---- the mouse

TEST_CASE("DeluQ window: a drag of 200 is the whole way, Shift is finer, and it is one gesture", "[deluq][window][mouse]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	Shop shop;
	shop.turnTo(1, .25f);
	Host host(shop.plugin);
	Mouse mouse{shop, shop.control(1)};
	mouse.press(20, 260); // wherever it is grabbed
	CHECK(host.heard.empty());
	mouse.dragUp(50);
	CHECK(shop.control(1).isDragged());
	CHECK(std::abs(shop.model.knob(1).place - .5f) < .001f);
	mouse.mods = juce::ModifierKeys(juce::ModifierKeys::leftButtonModifier | juce::ModifierKeys::shiftModifier);
	mouse.dragUp(100);
	CHECK(std::abs(shop.model.knob(1).place - .525f) < .001f);
	mouse.dragUp(-900);
	mouse.release(-900);
	auto const heard = host.taken();
	CHECK(heard.front() == "2 [");
	CHECK(heard.back() == "2 ]");
	CHECK(std::ranges::count(heard, "2 [") == 1);
	CHECK_FALSE(shop.control(1).isDragged());
	mouse.click(0, 170); // a click turns nothing
	CHECK(host.taken().empty());
	mouse.control.mouseDoubleClick(mouse.event(mouse.down, 2));
	shop.window().refresh();
	CHECK_FALSE(shop.model.knob(1).set);
	CHECK(host.taken() == std::vector<std::string>{"2 [", "2 =", "2 ]"});
	float const own = shop.model.knob(1).place;
	mouse.wheel(1);
	CHECK(std::abs(shop.model.knob(1).place - own - .01f) < .001f);
}

TEST_CASE("DeluQ window: closed in the middle of a drag, it ends the gesture", "[deluq][window][mouse]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	Shop shop;
	Host host(shop.plugin);
	Mouse mouse{shop, shop.control(1)};
	mouse.press(0, 170);
	mouse.dragUp(50);
	shop.editor.reset();
	CHECK(host.heard.back() == "2 ]");
	CHECK_FALSE(shop.plugin.deluq().knobs[1].held());
}

TEST_CASE("DeluQ window: the cells of CHORUS and WAVE", "[deluq][window][mouse]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	Shop shop;
	Mouse mouse{shop, shop.control(7)};
	for (auto const& [y, text] : std::map<float, std::string>{{220, "OFF"}, {187, "I"}, {154, "II"}, {121, "FAST"}}) {
		mouse.click(3, y);
		CHECK(shop.model.knob(7).text == text);
	}
	mouse.click(3, 121);
	mouse.press(3, 121);
	mouse.dragUp(-41); // two places of 20
	mouse.release(-41);
	CHECK(shop.model.knob(7).text == "I");
	mouse.wheel(1);
	CHECK(shop.model.knob(7).text == "II");

	Shop acid("303", "A02 ACID");
	Mouse other{acid, acid.control(7)};
	auto const own = acid.model.knob(7).text;
	other.click(16, 153); // the lever
	CHECK(acid.model.knob(7).text != own);
	other.click(16, 153);
	CHECK(acid.model.knob(7).text == own);
	other.click(-20, 172);
	auto const low = acid.model.knob(7).text;
	other.click(-20, 134);
	CHECK(acid.model.knob(7).text != low);
	CHECK(acid.model.knob(7).set);
}

TEST_CASE("DeluQ window: an idle control doesn't turn", "[deluq][window][mouse]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	Shop shop("MINI", "A08 WHISTLE");
	REQUIRE(shop.model.knob(3).idle);
	Host host(shop.plugin);
	Mouse mouse{shop, shop.control(3)};
	mouse.press(0, 169);
	mouse.dragUp(40);
	mouse.release(40);
	mouse.wheel(1);
	shop.focusOn(shop.control(3));
	shop.key(Key::upKey);
	CHECK(host.heard.empty());
}

TEST_CASE("DeluQ window: MODEL by a click, a drag and the wheel", "[deluq][window][mouse][m24]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	Clock clock;
	Shop shop("M24", "M02 SOFT BRASS");
	auto& overlay = shop.window().overlay();
	Mouse mouse{shop, shop.control(0)};
	int const filter = shop.model.mapPlace();
	shop.turnTo(1, .7f);

	mouse.click(0, 169);
	REQUIRE(overlay.kind() == Overlay::Kind::Map);
	auto const at = [&](juce::Point<float> point) {
		auto const now = juce::Time::getCurrentTime();
		return juce::MouseEvent(juce::Desktop::getInstance().getMainMouseSource(), point, juce::ModifierKeys::leftButtonModifier, 0, 0, 0, 0, 0, &overlay, &overlay,
		                        now, point, now, 1, false);
	};
	overlay.mouseUp(at({360, 340})); // outside
	CHECK(overlay.kind() == Overlay::Kind::None);
	CHECK(shop.model.knob(1).set);
	mouse.click(0, 169);
	int const fold = modelNamed(shop, "FOLD");
	overlay.mouseUp(at(overlay.rowBounds(fold).getCentre()));
	CHECK(overlay.kind() == Overlay::Kind::None);
	CHECK(shop.model.mapPlace() == fold);
	CHECK_FALSE(shop.model.knob(1).set);
	CHECK(shop.window().hasPutBack());
	shop.button(ButtonKind::PutBack).press();
	CHECK(shop.model.mapPlace() == filter);

	mouse.press(0, 169);
	mouse.dragUp(3);
	CHECK(overlay.kind() == Overlay::Kind::None);
	mouse.dragUp(25);
	CHECK(overlay.kind() == Overlay::Kind::Map);
	CHECK(shop.model.mapPlace() == filter + 2);
	CHECK(shop.model.knob(1).set); // until it is let go of
	mouse.dragUp(0);
	mouse.release();
	CHECK(overlay.kind() == Overlay::Kind::None);
	CHECK(shop.model.mapPlace() == filter);
	CHECK(shop.model.knob(1).set);
	mouse.press(0, 169);
	mouse.dragUp(1000); // it stops at the end
	mouse.release(1000);
	CHECK(shop.model.mapPlace() == 20);
	CHECK_FALSE(shop.model.knob(1).set);
	shop.button(ButtonKind::PutBack).press();

	mouse.wheel(1);
	mouse.wheel(1);
	CHECK(overlay.kind() == Overlay::Kind::None);
	CHECK(shop.model.mapPlace() == filter + 2);
	CHECK(shop.model.knob(1).set);
	clock += 500;
	shop.window().settle();
	CHECK_FALSE(shop.model.knob(1).set);
	CHECK(shop.says().starts_with("Now "));
	shop.button(ButtonKind::PutBack).press();
	CHECK(shop.model.mapPlace() == filter);
	CHECK(shop.model.knob(1).set);
}

// ---- the keyboard

TEST_CASE("DeluQ window: Tab goes through everything in order and round", "[deluq][window][keys]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	Shop shop("RXL", "R06 COWBELL");
	CHECK_FALSE(shop.key(Key::spaceKey)); // without a focus every key is the host's
	CHECK_FALSE(shop.key(Key::returnKey));
	CHECK_FALSE(shop.key('A', 0, 'a'));
	std::vector<std::string> spoken;
	shop.key(Key::tabKey);
	auto* const first = shop.window().focused();
	do {
		REQUIRE(shop.window().focused() != nullptr);
		spoken.push_back(shop.window().focused()->spoken().toStdString());
		shop.key(Key::tabKey);
	} while (shop.window().focused() != first && spoken.size() < 40);
	CHECK(spoken.size() == 15);
	CHECK(spoken[0] == "RXL, synth, chosen");
	CHECK(spoken[1] == "Previous preset");
	CHECK(spoken[2] == "Next preset");
	CHECK(spoken[3] == "Preset, R06 COWBELL, 6 of 15");
	CHECK(spoken[4] == "Load file");
	CHECK(spoken[5] == "Pitch");
	CHECK(spoken[13] == "Window size, 100 %");
	CHECK(spoken[14] == "About");
	shop.key(Key::tabKey, juce::ModifierKeys::shiftModifier);
	CHECK(shop.window().focused() == &shop.button(ButtonKind::About));
	Mouse{shop, shop.control(2)}.click(0, 169); // a click takes it away, and gives none
	CHECK(shop.window().focused() == nullptr);
	CHECK_FALSE(shop.key(Key::spaceKey));
}

TEST_CASE("DeluQ window: the keys of a control", "[deluq][window][keys]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	Shop shop;
	shop.turnTo(1, .5f);
	shop.focusOn(shop.control(1));
	auto const place = [&] { return shop.model.knob(1).place; };
	auto const isAt = [&](float to) { return std::abs(place() - to) < .0001f; };
	CHECK(shop.key(Key::upKey));
	CHECK(isAt(.51f));
	CHECK(shop.key(Key::downKey, juce::ModifierKeys::shiftModifier));
	CHECK(isAt(.509f));
	CHECK(shop.key(Key::pageUpKey));
	CHECK(isAt(.609f));
	CHECK(shop.key(Key::homeKey));
	CHECK(isAt(0));
	CHECK(shop.key(Key::endKey));
	CHECK(isAt(1));
	CHECK_FALSE(shop.key(Key::spaceKey)); // Live's
	CHECK_FALSE(shop.key(Key::returnKey));
	CHECK_FALSE(shop.key('Q', 0, 'q'));
	CHECK_FALSE(shop.key('S', juce::ModifierKeys::commandModifier));
	CHECK(shop.key(Key::deleteKey));
	CHECK_FALSE(shop.model.knob(1).set);
	CHECK(shop.key(Key::rightKey));
	CHECK(shop.window().focused() == &shop.control(2));
	CHECK(shop.key(Key::escapeKey));
	CHECK(shop.window().focused() == nullptr);
	shop.focusOn(shop.control(7));
	shop.key(Key::homeKey);
	CHECK(shop.model.knob(7).text == "OFF");
	shop.key(Key::upKey);
	CHECK(shop.model.knob(7).text == "I");
}

TEST_CASE("DeluQ window: MODEL and its map by keys", "[deluq][window][keys][m24]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	Clock clock;
	Shop shop("M24", "M02 SOFT BRASS");
	shop.focusOn(shop.control(0));
	shop.key(Key::upKey);
	CHECK(shop.model.mapPlace() == 1);
	shop.key(Key::pageUpKey);
	CHECK(shop.model.asked().map()[size_t(shop.model.mapPlace())].name == "PHASE");
	shop.key(Key::endKey);
	CHECK(shop.model.mapPlace() == 20);
	shop.key(Key::deleteKey);
	CHECK(shop.model.mapPlace() == 0);
	shop.key(Key::returnKey);
	auto& overlay = shop.window().overlay();
	REQUIRE(overlay.kind() == Overlay::Kind::Map);
	CHECK(overlay.hot() == 0);
	shop.key(Key::downKey);
	shop.key(Key::rightKey);
	CHECK(shop.model.asked().map()[size_t(overlay.hot())].name == "WAVES");
	shop.key('S', 0, 's');
	CHECK(shop.model.asked().map()[size_t(overlay.hot())].name == "STRINGS");
	shop.key(Key::escapeKey);
	CHECK(overlay.kind() == Overlay::Kind::None);
	CHECK(shop.model.mapPlace() == 0);
	CHECK(shop.window().focused() == &shop.control(0));
	shop.key(Key::returnKey);
	shop.key(Key::downKey);
	shop.key(Key::spaceKey);
	CHECK(shop.model.mapPlace() == 1);
	CHECK(overlay.kind() == Overlay::Kind::None);
}

TEST_CASE("DeluQ window: the list of presets", "[deluq][window][keys]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	Shop shop;
	auto& overlay = shop.window().overlay();
	shop.button(ButtonKind::Preset).press();
	REQUIRE(overlay.kind() == Overlay::Kind::Presets);
	CHECK_FALSE(overlay.isByKeys());
	CHECK_FALSE(shop.key(Key::downKey)); // opened with the mouse it is the mouse's
	overlay.close();
	shop.focusOn(shop.button(ButtonKind::Preset));
	shop.key(Key::returnKey);
	CHECK(overlay.hot() == 16);
	shop.key(Key::rightKey);
	CHECK(overlay.hot() == 27);
	shop.key(Key::pageUpKey);
	shop.key(Key::pageUpKey);
	CHECK(overlay.hot() == 5);
	shop.key('O', 0, 'o');
	CHECK(overlay.rows()[overlay.hot()] == "T09 ORGAN 1");
	shop.key(Key::returnKey);
	CHECK(shop.model.name() == "T09 ORGAN 1");
	shop.loadState(unknownState());
	CHECK_FALSE(shop.button(ButtonKind::Preset).isEnabled());
	CHECK_FALSE(shop.button(ButtonKind::Next).isEnabled());
	shop.button(ButtonKind::Tab, 0).press();
	shop.button(ButtonKind::Preset).press();
	CHECK(overlay.rows().size() == 33);
	for (int i = 0; i < 33; i++) {
		CHECK(shop.editor->getLocalBounds().toFloat().contains(overlay.rowBounds(i)));
	}
	overlay.choose(0);
	CHECK(shop.model.synth() == -1);
}

// ---- the strip

TEST_CASE("DeluQ window: what the strip says first", "[deluq][window][strip]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	Shop shop("DRUM", "D02 SNARE");
	auto& next = shop.button(ButtonKind::Next);
	shop.turnTo(1, .4f);
	shop.window().hover(&next);
	CHECK(shop.says() == "Next: D03 CLOSED HAT.");
	next.press();
	CHECK(shop.says() == "Loaded D03 CLOSED HAT. 1 knob you turned on D02 SNARE is gone."); // though the pointer still rests on Next
	CHECK(shop.window().announced().toStdString() == shop.says());
	shop.window().unhover(&next);
	CHECK(shop.says().starts_with("Loaded"));
	shop.window().hover(&shop.control(1));
	CHECK(shop.says().starts_with("Drop"));
	CHECK(shop.window().hasPutBack()); // help has the words, the button stays
	shop.window().unhover(&shop.control(1));
	CHECK(shop.says() == "Put back brings D02 SNARE with the 1 knob you turned.");
	loadFileNamed(shop, "A.XML", "nothing");
	shop.window().hover(&shop.control(1));
	CHECK(shop.window().says().look == Window::Said::Look::Warning);
	CHECK_FALSE(shop.button(ButtonKind::PutBack).isVisible());
	CHECK(shop.button(ButtonKind::Cross).isVisible());
	shop.window().fileDragEnter({"a.xml", "b.xml"}, 0, 0);
	CHECK(shop.says() == "Only one file at a time.");
	shop.window().fileDragExit({});
	CHECK(shop.window().says().look == Window::Said::Look::Warning);
	shop.focusOn(shop.control(0));
	shop.key(Key::escapeKey);
	CHECK(shop.window().says().look != Window::Said::Look::Warning);
}

// ---- the screen reader

TEST_CASE("DeluQ window: a screen reader hears what each state is", "[deluq][window][reader]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	Shop shop("MINI", "A08 WHISTLE");
	auto const heard = [&](int knob) {
		auto const handler = shop.control(knob).createAccessibilityHandler();
		return handler->getTitle() + "; " + handler->getValueInterface()->getCurrentValueAsString() + "; " + handler->getDescription();
	};
	CHECK(heard(0).startsWith("Cutoff; "));
	CHECK(heard(0).endsWith("; preset's own"));
	shop.turnTo(0, .3f);
	CHECK(heard(0).endsWith("; set"));
	CHECK(heard(3).endsWith("; not in use, no effect"));
	auto const handler = shop.control(0).createAccessibilityHandler();
	CHECK(handler->getRole() == juce::AccessibilityRole::slider);
	handler->getValueInterface()->setValue(.6);
	CHECK(std::abs(shop.model.knob(0).place - .6f) < .001f);
	CHECK(shop.button(ButtonKind::Tab, kFm).createAccessibilityHandler()->getTitle() == "FM1-8P, synth");
	CHECK(shop.button(ButtonKind::Tab, kMini).createAccessibilityHandler()->getTitle() == "MINI, synth, chosen");
	CHECK(shop.window().createAccessibilityHandler()->getTitle() == "DeluQ");
	for (auto const& [shown, spoken] : std::map<std::string, std::string>{{"RES", "Resonance"}, {"ENV AMT", "Envelope amount"}, {"ENV MOD", "Envelope amount"},
	         {"OSC MIX", "Oscillator mix"}, {"T DECAY", "Tone decay"}, {"N FILTER", "Noise filter"}, {"SWP TIME", "Sweep time"}, {"FM PITCH", "F M pitch"},
	         {"FM", "F M amount"}, {"FM 2", "F M amount 2"}, {"N PITCH", "Noise pitch"}, {"DROPTIME", "Drop time"}, {"N DECAY", "Noise decay"}, {"CUTOFF", "Cutoff"}}) {
		CHECK(spokenName(shown) == spoken);
	}
}

// ---- its size

TEST_CASE("DeluQ window: its size, by the corner or the list, is kept", "[deluq][window][size]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	SynthProcessor plugin;
	auto const open = [&] { return std::make_unique<DeluqEditor>(plugin); };
	auto editor = open();
	CHECK(editor->getWidth() == 900);
	CHECK(editor->getHeight() == 450);
	CHECK(editor->isResizable());
	editor->window().fits = [](int size) { return size < 200; };
	editor->window().overlay().open(Overlay::Kind::Sizes, false);
	editor->window().overlay().choose(4); // too large: it says so and stays open
	CHECK(editor->getWidth() == 900);
	CHECK(editor->window().overlay().kind() == Overlay::Kind::Sizes);
	editor->window().overlay().setHot(4);
	CHECK(editor->window().says().text == "200 % doesn't fit this screen.");
	editor->window().overlay().choose(2);
	CHECK(editor->getWidth() == 1080);
	CHECK(editor->window().size() == 150);
	editor->setBoundsConstrained({0, 0, 3000, 400});
	CHECK(editor->getWidth() == 2 * editor->getHeight());
	CHECK(editor->getWidth() <= 1440);
	editor->setSize(1440, 720);
	editor.reset();
	auto const state = saved(plugin);
	SynthProcessor other;
	load(other, state);
	CHECK(DeluqEditor(other).getWidth() == 1440);
}
