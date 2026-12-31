#include "DeluqHelp.h"
#include <algorithm>
#include <array>
#include <juce_core/juce_core.h>

namespace deluq {
namespace {
struct Name {
	char const *shown, *written, *spoken;
};
constexpr std::array kNames{Name{"RES", "Resonance", "Resonance"},
                            Name{"ENV AMT", "Envelope amount", "Envelope amount"},
                            Name{"ENV MOD", "Envelope amount", "Envelope amount"},
                            Name{"OSC MIX", "Oscillator mix", "Oscillator mix"},
                            Name{"T DECAY", "Tone decay", "Tone decay"},
                            Name{"N FILTER", "Noise filter", "Noise filter"},
                            Name{"N PITCH", "Noise pitch", "Noise pitch"},
                            Name{"N DECAY", "Noise decay", "Noise decay"},
                            Name{"SWP TIME", "Sweep time", "Sweep time"},
                            Name{"DROPTIME", "Drop time", "Drop time"},
                            Name{"FM PITCH", "FM pitch", "F M pitch"},
                            Name{"FM", "FM", "F M amount"},
                            Name{"FM 2", "FM 2", "F M amount 2"},
                            Name{"FM 3", "FM 3", "F M amount 3"}};

std::string firstLarge(std::string const& name) {
	auto const text = juce::String::fromUTF8(name.c_str());
	return (text.substring(0, 1).toUpperCase() + text.substring(1).toLowerCase()).toStdString();
}
/// "RES:100 SLOPE:24" in a sentence is "RES 100, SLOPE 24".
std::string inSentence(std::string const& value) {
	auto const text = juce::String::fromUTF8(value.c_str());
	return (text.containsChar(':') ? text.replace(" ", ", ").replace(":", " ") : text).toStdString();
}
} // namespace

std::string spokenName(std::string const& name) {
	auto const at = std::ranges::find(kNames, name, &Name::shown);
	return at != kNames.end() ? at->spoken : firstLarge(name);
}
std::string writtenName(std::string const& name) {
	auto const at = std::ranges::find(kNames, name, &Name::shown);
	return at != kNames.end() ? at->written : firstLarge(name);
}

std::string sentence(std::string const& line) {
	juce::StringArray words = juce::StringArray::fromTokens(juce::String::fromUTF8(line.c_str()), " ", "");
	for (int i = 0; i < words.size(); i++) {
		if (words[i] != "FM") {
			words.set(i, i == 0 ? words[i].substring(0, 1) + words[i].substring(1).toLowerCase() : words[i].toLowerCase());
		}
	}
	return words.joinIntoString(" ").toStdString();
}

std::string helpOfControl(int synth, int knob, Shown const& shown, HelpFor how) {
	std::string const name = writtenName(shown.name) + " (Knob " + std::to_string(knob + 1) + ")";
	std::string const back = how.keys ? "press Delete" : "double-click";
	if (shown.idle) {
		return name + " changes nothing with the sound as it is now.";
	}
	std::string const preset = inSentence(shown.presetText);
	if (synth == 1 && (knob == 4 || knob == 6)) { // the 303's, which only some notes have
		return name + (knob == 4 ? ". For notes of velocity 100 and up. " : ". For a note begun before the last one ends. ")
		       + (shown.set ? std::string(how.keys ? "Press Delete" : "Double-click") + " for the preset's " + preset + "."
		                    : "This is the preset's own value.");
	}
	return shown.set ? name + ". The preset has " + preset + ": " + back + " for that." : name + ". This is the preset's own value.";
}

std::string helpOfMap(std::string const& line, HelpFor how) {
	return "Model (Knob 1). " + sentence(line) + ". " + (how.keys ? "Return opens the map" : how.narrow ? "Click for all 21" : "Click for the map of all 21") + ".";
}
std::string helpOfPlace(Place const& place) {
	std::string line = sentence(place.line);
	if (!line.starts_with("FM ")) {
		line = juce::String::fromUTF8(line.c_str()).substring(0, 1).toLowerCase().toStdString() + line.substr(1);
	}
	return place.name + ": " + line + ". Knobs you turned take the new model's own values.";
}

} // namespace deluq
