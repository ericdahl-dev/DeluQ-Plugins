// What the window's strip says when a sound was replaced, put back or refused: every sentence, with the names cut to fit.
#pragma once
#include <string>

namespace deluq {

/// Why a file wasn't loaded.
enum class Refusal {
	None,
	NotOurs,    ///< a preset, but for none of the six synths
	Unreadable, ///< damaged, or no preset at all
	Unopened,   ///< the file can't be opened
	Several,    ///< more than one at once
};

/// What a sound loses when it is replaced.
struct Loss {
	int knobs = 0;       ///< set ones that count
	bool turned = false; ///< all of those were turned in this window
	bool own = false;    ///< it came with a set and isn't one of the plugin's presets as they are
	[[nodiscard]] bool any() const { return knobs > 0 || own; }
};

/// What just happened, for the strip.
struct Event {
	enum class Kind {
		None,
		Loaded,     ///< `name` in place of `other`, which lost `loss`
		HostLoaded, ///< the same, by the host
		Model,      ///< M24's model is `name` now and was `other`
		PutAside,   ///< `name` plays, and the set's own sound isn't in the set any more
		Changed,    ///< `name` is back, and `other` can be put back now
		Returned,   ///< `name` is back with what it had, and there is nothing to put back
		OwnBack,    ///< the set's own sound is back, which this version can't play
		Refused,    ///< `other`, a file; `name` goes on
	};
	Kind kind = Kind::None;
	std::string name = {}, other = {};
	std::string model = {}, otherModel = {}; ///< M24's, where the two sounds have one name
	Loss loss = {};                     ///< of `other`; for Returned what `name` came back with
	Refusal refusal = Refusal::None;
	int number = 0; ///< another one for each event
};

/// What Put back brings: the first is `synth` if that isn't the one shown.
struct Offer {
	std::string synth = {}, name = {}, model = {};
	Loss loss = {};
	bool aside = false; ///< a sound that this version can't play
};

/// How many characters a name keeps: where it stands with another one, and alone. The window gives less where a sentence is too wide.
struct Room {
	int two = 20;
	int one = 24;
};

std::string cutName(std::string const& name, int longest);
/// A file's name loses its middle, so that its ending stays.
std::string cutFile(std::string const& name, int longest);
/// "3 knobs you turned" or "3 set knobs".
std::string knobsOf(Loss const& loss);
std::string wordsOf(Event const& event, Room room = {});
std::string wordsOf(Offer const& offer, Room room = {});

} // namespace deluq
