#include "DeluqAsked.h"

namespace deluq {

std::array<float, kKnobs> Asked::load(Loaded const& playing) {
	std::lock_guard const lock(mutex_);
	synth_->load(playing.engine, playing.record);
	synth_->turn(playing.positions);
	std::array<float, kKnobs> places{};
	for (int i = 0; i < kKnobs; i++) {
		places[size_t(i)] = hostValueOf(synth_->position(i));
	}
	return places;
}

void Asked::clear() {
	std::lock_guard const lock(mutex_);
	synth_->load({}, {});
}

void Asked::follow(Knobs const& knobs) const {
	synth_->turn(knobs.positions());
}

juce::String Asked::knobText(int knob, float value) const {
	std::lock_guard const lock(mutex_);
	return juce::String::fromUTF8(synth_->textForHost(knob, positionOf(value)).c_str());
}

Shown Asked::shown(int knob, Knobs const& knobs) const {
	std::lock_guard const lock(mutex_);
	Shown shown;
	if (!synth_->isThere()) {
		return shown;
	}
	follow(knobs);
	Knob::Word const word = knobs[knob].word();
	auto const info = synth_->knob(knob);
	int32_t const own = synth_->position(knob);
	int32_t const now = word.set() ? positionOf(word.value) : own;
	shown.name = info.name;
	shown.text = synth_->text(knob, now);
	shown.presetText = synth_->text(knob, own);
	shown.bipolar = info.bipolar;
	shown.choices = info.choices;
	shown.place = hostValueOf(now);
	shown.preset = hostValueOf(own);
	shown.set = word.set();
	shown.idle = synth_->isIdle(knob);
	if (shown.idle) {
		shown.why = synth_->whyIdle(knob);
		if (shown.why.empty() && shown.text != "GATE") {
			shown.why = "NO EFFECT";
		}
	}
	shown.automated = knobs[knob].movedByHost();
	return shown;
}

float Asked::placeOfPreset(int knob, Knobs const& knobs) const {
	std::lock_guard const lock(mutex_);
	if (!synth_->isThere()) {
		return knobs[knob].word().value;
	}
	follow(knobs);
	return hostValueOf(synth_->position(knob));
}

bool Asked::hasMap() const {
	std::lock_guard const lock(mutex_);
	return synth_->places() > 0;
}
std::vector<Place> Asked::map() const {
	std::lock_guard const lock(mutex_);
	std::vector<Place> all;
	for (int i = 0; i < synth_->places(); i++) {
		all.push_back(synth_->place(i));
	}
	return all;
}
int Asked::mapPlace(float value) const {
	std::lock_guard const lock(mutex_);
	return synth_->placeOf(positionOf(value));
}
float Asked::mapValue(int place) const {
	std::lock_guard const lock(mutex_);
	return hostValueOf(synth_->placePosition(place));
}
int Asked::mapPlaceNow(Knobs const& knobs) const {
	std::lock_guard const lock(mutex_);
	return synth_->placeOf(knobs.positions()[0]);
}
std::string Asked::settingText(int page, int slot) const {
	std::lock_guard const lock(mutex_);
	return synth_->settingText(page, slot);
}
int Asked::setting(int page, int slot) const {
	std::lock_guard const lock(mutex_);
	return synth_->setting(page, slot);
}

} // namespace deluq
