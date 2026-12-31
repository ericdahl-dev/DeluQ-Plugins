// The presets that come in the plugin: DeluQ's own, of its six synths.
#pragma once
#include <string>
#include <string_view>
#include <vector>

namespace deluq {

struct Preset {
	std::string synth; ///< As DeluQ names it: FM1-8P, 303, MINI, DRUM, RXL or M24
	std::string name;  ///< Its file's, without the ending
	std::string_view xml;
};

/// All of them, by synth in the order above, then by name.
std::vector<Preset> const& presets();
struct Range {
	int first, count;
};
/// A synth's, 0 to 5 in the order above.
Range presetsOf(int synth);
/// The one a synth plays when it is chosen for the first time.
int firstOf(int synth);
/// The one a new plugin plays, FM1-8P's SOUNDTRACK.
Preset const& firstPreset();

/// What the player reads if a file isn't of one of the six synths.
inline constexpr char const* kNotOurs = "This preset isn't for one of DeluQ's synths (FM1-8P, 303, MINI, DRUM, RXL, M24)";

} // namespace deluq
