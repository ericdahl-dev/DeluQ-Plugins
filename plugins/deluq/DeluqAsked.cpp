#include "DeluqAsked.h"

namespace deluq {
namespace numbered = hosted::numbered;

std::array<float, kKnobs> Asked::load(hosted::Slot const& playing, Knobs::Positions const& positions) {
	std::lock_guard const lock(mutex_);
	slot_.set(hosted::Kind::NONE);
	char record[hosted::Slot::kMaxRecordText];
	slot_.readTag("hostedEngine", playing.savedName());
	if (playing.recordText(record) != 0) {
		slot_.readTag("hostedRecord", record);
	}
	slot_.applyControls(positions);
	std::array<float, kKnobs> places{};
	for (int i = 0; i < kKnobs; i++) {
		places[size_t(i)] = numbered::hostValueOf(slot_.controlPosition(i, hosted::Slot::kUnset));
	}
	return places;
}

void Asked::clear() {
	std::lock_guard const lock(mutex_);
	slot_.set(hosted::Kind::NONE);
}

void Asked::follow(Knobs const& knobs) const {
	slot_.applyControls(knobs.positions());
}

juce::String Asked::knobText(int knob, float value) const {
	std::lock_guard const lock(mutex_);
	if (!slot_) {
		return "--";
	}
	char text[64];
	numbered::knobText(*slot_.get(), knob, numbered::positionOf(value), text);
	return juce::String::fromUTF8(text);
}

Shown Asked::shown(int knob, Knobs const& knobs) const {
	std::lock_guard const lock(mutex_);
	Shown shown;
	if (!slot_) {
		return shown;
	}
	follow(knobs);
	Knob::Word const word = knobs[knob].word();
	auto const info = slot_.controlInfo(knob);
	int32_t const own = slot_.controlPosition(knob, hosted::Slot::kUnset);
	int32_t const now = word.set() ? numbered::positionOf(word.value) : own;
	char text[64];
	shown.name = info.name;
	slot_.controlText(knob, now, text);
	shown.text = text;
	slot_.controlText(knob, own, text);
	shown.presetText = text;
	shown.bipolar = info.bipolar;
	shown.choices = info.choices;
	shown.place = numbered::hostValueOf(now);
	shown.preset = numbered::hostValueOf(own);
	shown.set = word.set();
	shown.idle = slot_.controlIdle(knob);
	if (shown.idle) {
		shown.why = slot_.controlIdleWhy(knob);
		if (shown.why.empty() && shown.text != "GATE") {
			shown.why = "NO EFFECT";
		}
	}
	shown.automated = knobs[knob].movedByHost();
	return shown;
}

float Asked::placeOfPreset(int knob, Knobs const& knobs) const {
	std::lock_guard const lock(mutex_);
	if (!slot_) {
		return knobs[knob].word().value;
	}
	follow(knobs);
	return numbered::hostValueOf(slot_.controlPosition(knob, hosted::Slot::kUnset));
}

bool Asked::hasMap() const {
	std::lock_guard const lock(mutex_);
	return slot_.places(0) > 0;
}
std::vector<Place> Asked::map() const {
	std::lock_guard const lock(mutex_);
	std::vector<Place> all;
	for (int i = 0; i < slot_.places(0); i++) {
		auto const place = slot_.placeInfo(0, i);
		all.push_back({place.group, place.name, place.line});
	}
	return all;
}
int Asked::mapPlace(float value) const {
	std::lock_guard const lock(mutex_);
	return slot_.placeOf(0, numbered::positionOf(value));
}
float Asked::mapValue(int place) const {
	std::lock_guard const lock(mutex_);
	return numbered::hostValueOf(slot_.placePosition(0, place));
}
int Asked::mapPlaceNow(Knobs const& knobs) const {
	std::lock_guard const lock(mutex_);
	return slot_.placeOf(0, knobs.positions()[0]);
}
std::string Asked::settingText(int page, int slot) const {
	std::lock_guard const lock(mutex_);
	char text[64] = "";
	slot_.settingText(page, slot, slot_.setting(page, slot), text);
	return text;
}
int Asked::setting(int page, int slot) const {
	std::lock_guard const lock(mutex_);
	return slot_.setting(page, slot);
}

} // namespace deluq
