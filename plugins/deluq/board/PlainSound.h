// Which of the Deluge's own sounds this build plays: read before the firmware reads it, as the firmware makes things while it reads, and
// what isn't in this build would end the program.
#pragma once
#include <string_view>

namespace deluq::board {

enum class Kind {
	Hosted,  ///< one of the six synths
	Plain,   ///< one of the Deluge's own that this build has all of
	NotHere, ///< another sound of the Deluge's own
	Damaged, ///< no whole sound
};
/// `why` names what isn't here.
Kind kindOf(std::string_view text, std::string_view& why);

} // namespace deluq::board
