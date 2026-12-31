#include "DeluqWords.h"
#include <juce_core/juce_core.h>

namespace deluq {
namespace {
char const* const kCut = "\xe2\x80\xa6"; // …

std::string trimmedEnd(juce::String const& text) {
	return text.trimEnd().toStdString();
}
/// A name that was cut needs no period after it.
std::string sentences(std::string text) {
	return juce::String::fromUTF8(text.c_str()).replace(juce::String::fromUTF8(kCut) + ".", juce::String::fromUTF8(kCut)).toStdString();
}
std::string areGone(Loss const& loss) {
	return loss.knobs == 1 ? " is gone." : " are gone.";
}
/// "3 knobs you turned on D02 SNARE are gone."
std::string gone(Loss const& loss, std::string const& name) {
	return loss.knobs > 0 ? knobsOf(loss) + " on " + name + areGone(loss) : "The set's own " + name + " is gone.";
}
} // namespace

std::string cutName(std::string const& name, int longest) {
	auto const text = juce::String::fromUTF8(name.c_str());
	return text.length() <= longest ? name : trimmedEnd(text.substring(0, longest - 1)) + kCut;
}
std::string cutFile(std::string const& name, int longest) {
	auto const text = juce::String::fromUTF8(name.c_str());
	return text.length() <= longest
	           ? name
	           : trimmedEnd(text.substring(0, longest - 8)) + kCut + text.getLastCharacters(7).toStdString();
}

std::string knobsOf(Loss const& loss) {
	std::string const plural = loss.knobs == 1 ? "" : "s";
	std::string const count = std::to_string(loss.knobs);
	return loss.turned ? count + " knob" + plural + " you turned" : count + " set knob" + plural;
}

std::string wordsOf(Event const& event, Room room) {
	std::string const name = cutName(event.name, room.two), other = cutName(event.other, room.two);
	auto const refused = [&](std::string const& why) {
		return cutFile(event.other, room.two) + why + (event.name.empty() ? "" : " " + name + " is still playing.");
	};
	switch (event.kind) {
	case Event::Kind::None:
		return {};
	case Event::Kind::Loaded:
		if (event.name == event.other && event.loss.knobs > 0) {
			return sentences("Loaded " + cutName(event.name, room.one) + " again. The " + knobsOf(event.loss) + areGone(event.loss));
		}
		return sentences("Loaded " + name + ". " + gone(event.loss, other));
	case Event::Kind::HostLoaded:
		return sentences("The host loaded " + name + ". " + gone(event.loss, other));
	case Event::Kind::Model:
		return "Now " + event.name + ". " + knobsOf(event.loss) + " on " + event.other + " went back to " + event.name + "'s own.";
	case Event::Kind::PutAside:
		return sentences("Now " + name + ". Saving the set now drops its own sound; Put back brings it.");
	case Event::Kind::Changed:
		if (event.name != event.other) {
			return sentences(name + " is back. Put back now brings " + other + ".");
		}
		if (event.model != event.otherModel) {
			return cutName(event.name, room.one) + " on " + event.model + " is back. Put back now brings " + event.otherModel + ".";
		}
		return cutName(event.name, room.one) + " is back. Put back now brings it "
		       + (event.loss.knobs > 0 ? "with the " + knobsOf(event.loss) + "." : "as the set had it.");
	case Event::Kind::Returned:
		return event.loss.knobs > 0 ? cutName(event.name, room.one) + " is back, with the " + knobsOf(event.loss) + "."
		                            : cutName(event.name, room.one) + " is back.";
	case Event::Kind::OwnBack:
		return "The set's own sound is back.";
	case Event::Kind::Refused:
		switch (event.refusal) {
		case Refusal::NotOurs:
			return refused(" isn't a preset for these six synths.");
		case Refusal::Unreadable:
			return refused(" can't be read as a preset.");
		case Refusal::Unopened:
			return refused(" can't be opened.");
		case Refusal::Several:
			return "Drop one file at a time." + (event.name.empty() ? "" : " " + cutName(event.name, room.one) + " is still playing.");
		case Refusal::None:
			break;
		}
	}
	return {};
}

std::string wordsOf(Offer const& offer, Room room) {
	if (offer.aside) {
		return "Saving the set now drops its own sound. Put back brings it.";
	}
	std::string const name = cutName(offer.name, room.one) + (offer.model.empty() ? "" : " on " + offer.model);
	if (offer.loss.knobs == 0) {
		return sentences("Put back brings the set's own " + name + ".");
	}
	return "Put back brings " + (offer.synth.empty() ? "" : offer.synth + "'s ") + name + " with the " + knobsOf(offer.loss) + ".";
}

} // namespace deluq
