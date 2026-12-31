// The few shapes that everything in DeluQ's window is drawn with, in units of the design (720 x 360), and its fonts.
#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <string>
#include <vector>

namespace deluq {

using juce::Colour;

enum class Type { Medium, SemiBold, Bold, Saira, Jost, Chakra };
/// `size` is the em, as in CSS.
juce::Font font(Type type, float size);
float widthOf(juce::String const& text, juce::Font const& font);
/// The text, or as much of it as fits with "…" at its end.
juce::String fitted(juce::String const& text, juce::Font const& font, float width);
/// What the engines and the model give is UTF-8.
inline juce::String utf8(std::string const& text) {
	return juce::String::fromUTF8(text.c_str());
}
float contrast(Colour a, Colour b);

/// A fill: one color, or a gradient over the shape's own box.
struct Fill {
	enum class Kind { None, Plain, Down, Across, Round } kind = Kind::None;
	std::vector<std::pair<float, Colour>> stops = {};
	Fill() = default;
	Fill(Colour color) : kind(Kind::Plain), stops{{0.0f, color}} {} // NOLINT: a color is a fill
	Fill(Kind of, std::vector<std::pair<float, Colour>> its) : kind(of), stops(std::move(its)) {}
};
struct Line {
	Colour color;
	float width = 0;
};

/// One text as it was drawn, for tests: that it fits, that it can be read, and that no two lie over each other.
struct DrawnText {
	juce::String text;
	juce::Rectangle<float> box; ///< in the window
	float room = 0;             ///< how wide it may be; 0: not said
	float size = 0;
	Type type = Type::Medium;
	Colour color, on;
};
/// While one lives, each text drawn on this thread is noted.
class TextNotes {
public:
	TextNotes();
	~TextNotes();
	std::vector<DrawnText> all;
};

class Pen {
public:
	/// `origin`: where the graphics' own 0, 0 is in the window.
	Pen(juce::Graphics& graphics, juce::Point<float> origin);

	juce::Graphics& g;

	void shape(juce::Path const& path, Fill const& fill, Line line = {}, float opacity = 1);
	void box(float x, float y, float w, float h, Fill const& fill, float corner = 0, Line line = {}, float opacity = 1);
	void disc(float x, float y, float radius, Fill const& fill, Line line = {}, float opacity = 1);
	void line(float x1, float y1, float x2, float y2, Colour color, float width = 1, float opacity = 1);
	void line(juce::Point<float> from, juce::Point<float> to, Colour color, float width = 1);
	enum class At { Left, Middle, Right };
	/// y is the baseline; `on` is what it stands on and `room` how wide it may be, both only for tests.
	void text(float x, float y, juce::String const& text, Type type, float size, Colour color, At at, float room, Colour on);

private:
	juce::Point<float> const origin_;
};

/// `degrees` from straight up, clockwise.
juce::Point<float> polar(float x, float y, float radius, float degrees);
juce::Path ring(float x, float y, float inner, float outer, float from, float to);
/// A triangle whose tip is at `tip`, pointing along `degrees`.
juce::Path triangle(juce::Point<float> tip, float degrees, float size, float half);

} // namespace deluq
