// The second synth: of the same kind as the one that plays, with the same record and the same knobs, asked for names, texts, places and
// what is idle, and never rendered. The one that plays is the audio thread's alone. A lock of its own, which nothing else is taken under
// and the audio thread never takes, so that a host may ask for a text from any other thread.
#pragma once
#include "DeluqKnobs.h"
#include <mutex>
#include <string>
#include <vector>

namespace deluq {

/// One knob as a window shows it.
struct Shown {
	std::string name;     ///< the synth's; empty for one it has no use for
	std::string text;     ///< its value
	bool bipolar = false; ///< counted from the center
	int choices = 0;      ///< 0: any place; else the number of cells
	float place = 0.5f;   ///< 0 to 1
	float preset = 0.5f;  ///< where the preset has it
	std::string presetText;
	bool set = false;
	bool idle = false;    ///< changes nothing with the sound as it is
	std::string why;      ///< for an idle one, in a word or two; empty if the value says it
	bool automated = false;
	bool operator==(Shown const&) const = default;
};

/// One of the places of a knob that is a map of models.
struct Place {
	std::string group, name, line;
};

class Asked final : public Knob::Texts {
public:
	/// Another sound: of `playing`, whose record is read here. Gives what each knob shows.
	std::array<float, kKnobs> load(hosted::Slot const& playing, Knobs::Positions const& positions);
	/// No synth: a sound this version can't play.
	void clear();

	juce::String knobText(int knob, float value) const override;
	[[nodiscard]] Shown shown(int knob, Knobs const& knobs) const;
	/// What an unset knob shows, with the others as they are now.
	[[nodiscard]] float placeOfPreset(int knob, Knobs const& knobs) const;

	[[nodiscard]] bool hasMap() const;
	[[nodiscard]] std::vector<Place> map() const; ///< of the first knob; empty for a synth without one
	[[nodiscard]] int mapPlace(float value) const;
	[[nodiscard]] float mapValue(int place) const;
	[[nodiscard]] int mapPlaceNow(Knobs const& knobs) const;
	[[nodiscard]] std::string settingText(int page, int slot) const;
	[[nodiscard]] int setting(int page, int slot) const;

private:
	void follow(Knobs const& knobs) const;

	mutable std::mutex mutex_;
	mutable hosted::Slot slot_;
};

} // namespace deluq
