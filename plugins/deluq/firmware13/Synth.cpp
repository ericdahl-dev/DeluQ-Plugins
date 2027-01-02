// DeluQ's six synths as the shell asks them (../DeluqEngine.h), by engine/hosted. The build with the board's engine has this file too, and
// so it takes nothing of the engine around the synths.
#include "hosted/numbered_values.h"
#include "plugins/deluq/DeluqEngine.h"

namespace deluq {
namespace {
namespace numbered = hosted::numbered;
static_assert(kKnobs == hosted::Engine::kControls);
static_assert(kSynths == hosted::kNumEngines);
static_assert(kUnset == hosted::Slot::kUnset);

class HostedSynth final : public Synth {
public:
	void load(std::string const& engine, std::string const& record) override {
		slot_.set(hosted::Kind::NONE);
		if (engine.empty()) {
			return;
		}
		slot_.readTag("hostedEngine", engine.c_str());
		if (!record.empty()) {
			slot_.readTag("hostedRecord", record.c_str());
		}
	}
	bool isThere() const override { return bool(slot_); }
	void turn(Positions const& positions) override { slot_.applyControls(positions); }

	Knob knob(int knob) const override {
		auto const info = slot_.controlInfo(knob);
		return {.name = info.name, .bipolar = info.bipolar, .choices = info.choices};
	}
	std::string text(int knob, int32_t position) const override {
		char text[64];
		slot_.controlText(knob, position, text);
		return text;
	}
	std::string textForHost(int knob, int32_t position) const override {
		if (!slot_) {
			return "--";
		}
		char text[64];
		numbered::knobText(*slot_.get(), knob, position, text);
		return text;
	}
	int32_t position(int knob) const override { return slot_.controlPosition(knob, kUnset); }
	bool isIdle(int knob) const override { return slot_.controlIdle(knob); }
	std::string whyIdle(int knob) const override { return slot_.controlIdleWhy(knob); }

	int places() const override { return slot_.places(0); }
	Place place(int place) const override {
		auto const info = slot_.placeInfo(0, place);
		return {info.group, info.name, info.line};
	}
	int placeOf(int32_t position) const override { return slot_.placeOf(0, position); }
	int32_t placePosition(int place) const override { return slot_.placePosition(0, place); }

	int setting(int page, int slot) const override { return slot_.setting(page, slot); }
	std::string settingText(int page, int slot) const override {
		char text[64] = "";
		slot_.settingText(page, slot, slot_.setting(page, slot), text);
		return text;
	}

private:
	hosted::Slot slot_;
};
} // namespace

std::unique_ptr<Synth> makeSynth() {
	return std::make_unique<HostedSynth>();
}

char const* synthName(int synth) {
	return hosted::kEngines[synth].menuName;
}
bool isSynth(char const* savedName) {
	return hosted::kindOfSavedName(savedName) != hosted::Kind::NONE;
}

int knobNumber(int knob) {
	return numbered::numberOfKnob(knob);
}
char const* knobName(int knob) {
	return numbered::kKnobNames[knob];
}
int32_t positionOf(float hostValue) {
	return numbered::positionOf(hostValue);
}
float hostValueOf(int32_t position) {
	return numbered::hostValueOf(position);
}

} // namespace deluq
