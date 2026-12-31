// What the window's strip says about the thing under the pointer or with the keyboard focus, and what a screen reader says for a short name.
#pragma once
#include "DeluqAsked.h"
#include <string>

namespace deluq {

/// A synth's short name in full: "RES" is "Resonance".
std::string spokenName(std::string const& name);
/// The same as it is written in a sentence: FM stays FM.
std::string writtenName(std::string const& name);
/// Who asks.
struct HelpFor {
	bool keys = false;   ///< the keyboard has the focus: Delete and Return instead of the mouse
	bool narrow = false; ///< Put back stands beside it
};
std::string helpOfControl(int synth, int knob, Shown const& shown, HelpFor how);
std::string helpOfMap(std::string const& line, HelpFor how);
std::string helpOfPlace(Place const& place);
/// "Saw or square through a filter"
std::string sentence(std::string const& line);

} // namespace deluq
