// The six faces: a synth's colors, its panel, and how it draws one control, from what the control shows and the state it is in. Nothing
// here knows of the window around it, of the mouse or of the plugin, so that a control can be drawn at another place and size.
#pragma once
#include "DeluqAsked.h"
#include "DeluqPen.h"

namespace deluq {

struct Look {
	Colour top, bottom, ink, dim, head, band, track, edge, tick, mark, pointer;
	Colour strip, stripInk, stripDim; ///< the 303's smoked strip under the values; clear for the others
	Type type;
	float name, control, value, tag, scale; ///< the rows: three baselines and the middle of a dial, and how large dials are
	struct Heading {
		int first, count;
		char const* words;
		int color; ///< of `accents`
	};
	std::vector<Heading> headings;
	std::vector<Colour> accents;
	Colour inner; ///< the inner line of the focus
	[[nodiscard]] bool hasStrip() const { return !strip.isTransparent(); }
	/// What a value stands on.
	[[nodiscard]] Colour underValue() const { return hasStrip() ? strip : bottom; }
};
/// 0 to 5, in the order of the tabs.
Look const& lookOf(int synth);

/// The columns of the eight, in the window's units.
inline constexpr float kColumn = 87, kFirstColumn = 12, kWidth = 720, kHeight = 360, kRail = 48, kStrip = 332;
constexpr float middleOf(int column) {
	return kFirstColumn + kColumn * float(column) + kColumn / 2;
}

/// The hand on a control, and what else a face marks.
struct Touch {
	bool hover = false, dragged = false, focused = false;
	bool operator==(Touch const&) const = default;
};
/// For the control that is a map: where each model is, and which.
struct MapShown {
	struct Cell {
		int column, row;
	};
	std::vector<Cell> cells;
	int now = 0, preset = 0;
	std::string group;
	bool operator==(MapShown const&) const = default;
};
bool operator==(MapShown::Cell const& a, MapShown::Cell const& b);
/// A map's places as cells, a column for each group.
std::vector<MapShown::Cell> cellsOf(std::vector<Place> const& map);

/// Which of its positions a stepped control is at.
int cellOf(float place, int choices);
float placeOfCell(int cell, int choices);

/// What a panel's headings need of the sound.
struct Headings {
	std::string model;               ///< M24's
	bool isDrum = false;             ///< and whether it is a drum model
	bool hasSecond = false;          ///< and has a second output
	std::string type;                ///< RXL's
	bool sideBySide = false;         ///< RXL's oscillators aren't one bent by the other
	bool operator==(Headings const&) const = default;
};

void drawPanel(Pen& pen, int synth, Headings const& headings);
/// One control with its name, value and tag, around the vertical line x.
void drawControl(Pen& pen, int synth, int column, float x, Shown const& shown, Touch const& touch, MapShown const* map);
/// The map in full over the face: the model that plays filled, `hot` outlined.
void drawMap(Pen& pen, std::vector<Place> const& map, int now, int hot);
juce::Rectangle<float> mapCell(MapShown::Cell cell);

/// A group's or a model's name as a heading: "Duo", but "FM".
std::string asHeading(std::string const& name);

} // namespace deluq
