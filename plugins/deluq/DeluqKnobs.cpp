#include "DeluqKnobs.h"
#include "modulation/params/param.h"
#include "modulation/params/param_set.h"
#include <bit>
#include <cmath>

namespace deluq {
namespace {
namespace numbered = hosted::numbered;
constexpr float kSame = 0.000001f;
constexpr uint32_t kEcho = 500; ///< ms: for so long an old value may be one that the host sends back
constexpr uint32_t kSounds = (1u << 28) - 1;

bool same(float a, float b) {
	return std::abs(a - b) <= kSame;
}
uint64_t pair(float now, float before) {
	return uint64_t(std::bit_cast<uint32_t>(before)) << 32 | std::bit_cast<uint32_t>(now);
}
float nowOf(uint64_t told) {
	return std::bit_cast<float>(uint32_t(told));
}
float beforeOf(uint64_t told) {
	return std::bit_cast<float>(uint32_t(told >> 32));
}
constexpr int32_t kUnset = hosted::Slot::kUnset;
} // namespace

uint64_t Knob::packed(Word const& word) {
	return uint64_t(word.who) << 60 | uint64_t(word.sound & kSounds) << 32 | std::bit_cast<uint32_t>(word.value);
}
Knob::Word Knob::unpacked(uint64_t bits) {
	return {std::bit_cast<float>(uint32_t(bits)), Who(bits >> 60), uint32_t(bits >> 32) & kSounds};
}

Knob::Knob(int index, Texts const& texts)
    : RangedAudioParameter(juce::ParameterID(juce::String(numbered::numberOfKnob(index)), 1), numbered::kKnobNames[index]),
      texts_(texts), index_(index), word_(packed({})), told_(pair(0.5f, 0.5f)) {
}

void Knob::put(float value, Who who) {
	uint64_t was = word_.load(std::memory_order_relaxed);
	while (!word_.compare_exchange_weak(was, packed({value, who, unpacked(was).sound}), std::memory_order_acq_rel)) {
	}
}
void Knob::put(float value, Who who, uint32_t sound) {
	word_.store(packed({value, who, sound}), std::memory_order_release);
	hostMoved_.store(false, std::memory_order_relaxed);
}

void Knob::show(float value) {
	uint64_t was = word_.load(std::memory_order_acquire);
	while (!unpacked(was).set() && !word_.compare_exchange_weak(was, packed({value, Who::Nobody, unpacked(was).sound}), std::memory_order_acq_rel)) {
	}
}

void Knob::tell(bool always) {
	float const value = getValue();
	uint64_t const told = told_.load(std::memory_order_relaxed);
	if (!always && value == nowOf(told)) {
		return;
	}
	if (value != nowOf(told)) {
		told_.store(pair(value, nowOf(told)), std::memory_order_release);
	}
	toldAt_.store(clockMs(), std::memory_order_release);
	echoes_.store(true, std::memory_order_release);
	sendValueChangedMessageToListeners(value);
}

void Knob::begin() {
	held_.store(true, std::memory_order_relaxed);
	beginChangeGesture();
}
void Knob::end() {
	held_.store(false, std::memory_order_relaxed);
	endChangeGesture();
}

bool Knob::movedByHost() const {
	return hostMoved_.load(std::memory_order_acquire) && clockMs() - hostMovedAt_.load(std::memory_order_relaxed) < 1000;
}

void Knob::setValue(float value) {
	value = value > 0.0f ? (value < 1.0f ? value : 1.0f) : 0.0f; // not a number: 0
	uint64_t was = word_.load(std::memory_order_acquire);
	bool byHost = false;
	Word next;
	do {
		Word const now = unpacked(was);
		bool const justTold = clockMs() - toldAt_.load(std::memory_order_acquire) < kEcho;
		if (now.set()) {
			if (same(value, now.value)) {
				return;
			}
			// What a host sends back while the player still turns is taken, but it is the player's
			byHost = !(now.who == Who::Window && (held() || justTold));
		}
		else {
			uint64_t const told = told_.load(std::memory_order_acquire);
			if (same(value, nowOf(told))) {
				return;
			}
			if (justTold && same(value, beforeOf(told)) && echoes_.exchange(false, std::memory_order_acq_rel)) {
				tellAgain_.store(true, std::memory_order_release);
				return;
			}
			byHost = true;
		}
		next = {value, byHost ? Who::Host : Who::Window, now.sound};
	} while (!word_.compare_exchange_weak(was, packed(next), std::memory_order_acq_rel));
	if (byHost) {
		hostMovedAt_.store(clockMs(), std::memory_order_relaxed);
		hostMoved_.store(true, std::memory_order_release);
	}
}

juce::String Knob::getText(float value, int longest) const {
	auto const text = texts_.knobText(index_, value);
	return longest > 0 ? text.substring(0, longest) : text;
}

Knobs::Knobs(juce::AudioProcessor& plugin, Knob::Texts const& texts) {
	for (int i = 0; i < kKnobs; i++) {
		auto made = std::make_unique<Knob>(i, texts);
		knobs_[size_t(i)] = made.get();
		plugin.addParameter(made.release());
		read_[size_t(i)] = kUnset;
	}
}

void Knobs::play(uint64_t sound, UnpatchedParamSet& params) const {
	for (int i = 0; i < kKnobs; i++) {
		Knob::Word const word = (*this)[i].word();
		if (word.sound != (uint32_t(sound) & kSounds)) {
			continue;
		}
		auto& param = params.params[deluge::modulation::params::UNPATCHED_HOSTED_1 + i];
		int32_t const now = param.getCurrentValue();
		if (!word.set()) {
			param.setCurrentValueBasicForSetup(kUnset);
		}
		else if (now == kUnset || numbered::hostValueOf(now) != word.value) { // else it is the position the sound came with
			param.setCurrentValueBasicForSetup(numbered::positionOf(word.value));
		}
	}
}

void Knobs::loaded(uint64_t sound, Positions const& positions, std::array<float, kKnobs> const& places, Whose const& whose) {
	for (size_t i = 0; i < size_t(kKnobs); i++) {
		bool const set = positions[i] != kUnset;
		read_[i].store(positions[i], std::memory_order_relaxed);
		Who const who = !set ? Who::Nobody : whose[i] == Who::Nobody ? Who::Preset : whose[i];
		knobs_[i]->put(set ? numbered::hostValueOf(positions[i]) : places[i], who, uint32_t(sound) & kSounds);
	}
}

Knobs::Positions Knobs::positions() const {
	Positions now{};
	for (size_t i = 0; i < size_t(kKnobs); i++) {
		Knob::Word const word = knobs_[i]->word();
		int32_t const read = read_[i].load(std::memory_order_relaxed);
		now[i] = !word.set()                                                       ? kUnset
		         : read != kUnset && numbered::hostValueOf(read) == word.value ? read
		                                                                           : numbered::positionOf(word.value);
	}
	return now;
}

bool Knobs::changed() const {
	Positions const now = positions();
	for (size_t i = 0; i < size_t(kKnobs); i++) {
		if (now[i] != read_[i].load(std::memory_order_relaxed)) {
			return true;
		}
	}
	return false;
}

Whose Knobs::whose() const {
	Whose all{};
	for (size_t i = 0; i < size_t(kKnobs); i++) {
		all[i] = knobs_[i]->word().who;
	}
	return all;
}

void Knobs::tellAll() {
	for (Knob* const knob : knobs_) {
		knob->tell();
	}
}

} // namespace deluq
