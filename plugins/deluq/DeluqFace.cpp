#include "DeluqFace.h"
#include <algorithm>
#include <cmath>

namespace deluq {
namespace {
using Kind = Fill::Kind;
using At = Pen::At;
enum { kFm, k303, kMini, kDrum, kRxl, kM24 };

Colour rgb(uint32_t color) {
	return Colour(0xff000000u | color);
}
Colour const kWhite = rgb(0xffffff), kBlack = rgb(0);

Fill const kCap(Kind::Down, {{0, rgb(0xE8EBEE)}, {.48f, rgb(0xB9BFC6)}, {.52f, rgb(0x8C939B)}, {1, rgb(0xC7CCD1)}});
Fill const kKnob303(Kind::Round, {{0, rgb(0x6A6C6E)}, {.6f, rgb(0x343638)}, {1, rgb(0x1E1F20)}});
Fill const kSkirt(Kind::Round, {{0, rgb(0x4A4947)}, {.7f, rgb(0x1A1A19)}, {1, rgb(0x0A0A0A)}});
Fill const kKnobCap(Kind::Round, {{0, rgb(0x3B3A38)}, {1, rgb(0x111110)}});
Fill const kAluminum(Kind::Down, {{0, rgb(0xF4F4F2)}, {.5f, rgb(0xA9AAA9)}, {1, rgb(0xDADBD9)}});
Fill const kChrome(Kind::Down, {{0, kWhite}, {.45f, rgb(0x9FA5AA)}, {.55f, rgb(0x5E646A)}, {1, rgb(0xD9DDE0)}});
Fill const kHead(Kind::Round, {{0, rgb(0xFFFBF0)}, {.75f, rgb(0xEFE4CD)}, {1, rgb(0xD9C8A8)}});
Fill const kCymbal(Kind::Round, {{0, rgb(0xF7DE9A)}, {.5f, rgb(0xC99A45)}, {1, rgb(0x8A5F22)}});
Fill const kBell(Kind::Round, {{0, rgb(0xFFF1C4)}, {1, rgb(0xA87830)}});
Fill const kPaper(Kind::Round, {{0, rgb(0xF6FAEF)}, {1, rgb(0xE3ECD6)}});
Fill const kWood(Kind::Across, {{0, rgb(0x8A5630)}, {.35f, rgb(0x6E4022)}, {.7f, rgb(0x7C4B29)}, {1, rgb(0x532E17)}});
Fill const kWoodFoot(Kind::Down, {{0, rgb(0x8A5630)}, {1, rgb(0x532E17)}});
Fill const kButton(Kind::Down, {{0, rgb(0x5B636E)}, {1, rgb(0x454C56)}});
Fill const kLever(Kind::Down, {{0, rgb(0x55585A)}, {1, rgb(0x1E1F20)}});
Colour const kMapPaper = rgb(0xF0F6E6);

float angleOf(float place) {
	return -135 + 270 * place;
}

/// The scale of a dial: hollow is the preset's own value, solid is a set one, and a triangle is where the preset has it.
void drawScale(Pen& pen, Look const& look, float x, float y, Shown const& shown) {
	float const s = look.scale, inner = 31 * s, outer = 36 * s, gap = std::max(1.0f, 1.6f - (s - .98f) * 4);
	pen.shape(ring(x, y, inner, outer, -135, 135), look.track, look.edge.isTransparent() ? Line() : Line{look.edge, .8f});
	for (int k = 0; k <= 10; k++) {
		bool const large = k % 5 == 0;
		float const a = angleOf(float(k) / 10);
		pen.line(polar(x, y, outer + gap, a), polar(x, y, std::min(43.2f, outer + gap + (large ? 3.6f : 2.2f)), a), look.tick, large ? 1.4f : .9f);
	}
	if (shown.idle) {
		return;
	}
	auto const [from, to] = std::minmax({shown.bipolar ? angleOf(.5f) : -135.0f, angleOf(shown.place)});
	if (to - from >= 1) {
		if (shown.set) {
			pen.shape(ring(x, y, inner, outer, from, to), look.band);
		}
		else {
			pen.shape(ring(x, y, inner + .75f, outer - .75f, from, to), to - from >= 12 ? Fill(look.bottom) : Fill(), {look.band, 1.5f});
		}
	}
	if (shown.bipolar) {
		pen.line(polar(x, y, inner - 1, 0), polar(x, y, outer + 1, 0), look.ink, 1.5f);
	}
	if (shown.set) {
		float const a = angleOf(shown.preset);
		pen.shape(triangle(polar(x, y, inner + .5f, a), a + 180, 42.5f - inner, 4.6f), look.mark, {look.bottom, 1.2f});
	}
}

void drawFader(Pen& pen, Look const& look, float x, Shown const& shown, Colour color) {
	float const top = 112, bottom = 232;
	auto const at = [&](float place) { return bottom - place * (bottom - top); };
	for (int k = 0; k <= 10; k++) {
		bool const large = k % 5 == 0;
		pen.line(x + 12, at(float(k) / 10), x + (large ? 21.0f : 17.0f), at(float(k) / 10), look.tick, large ? 1.2f : .8f);
	}
	pen.box(x - 27, top, 6, bottom - top, look.track);
	if (!shown.idle) {
		auto const [from, to] = std::minmax({shown.bipolar ? at(.5f) : bottom, at(shown.place)});
		if (to - from >= 1) {
			if (shown.set) {
				pen.box(x - 27, from, 6, to - from, color);
			}
			else {
				pen.box(x - 26.25f, from + .75f, 4.5f, std::max(to - from - 1.5f, .5f), look.bottom, 0, {color, 1.5f});
			}
		}
		if (shown.bipolar) {
			pen.line(x - 29, at(.5f), x - 19, at(.5f), look.ink, 1.5f);
		}
		if (shown.set) {
			pen.shape(triangle({x - 28, at(shown.preset)}, 90, 7, 4), look.mark);
		}
	}
	pen.box(x - 3.5f, top - 5, 7, bottom - top + 10, rgb(0x0E1013), 3.5f);
	pen.line(x + 3.5f, top, x + 3.5f, bottom, rgb(0x5B636E), .8f);
	float const y = at(shown.place);
	pen.box(x - 14, y - 7, 28, 17, kBlack, 2, {}, .35f);
	pen.box(x - 14, y - 8.5f, 28, 17, kCap, 2, {rgb(0x1A1D20), .8f});
	pen.line(x - 13, y, x + 13, y, rgb(0x14171A), 2);
}

/// CHORUS: the most at the top, as on a fader.
void drawButtons(Pen& pen, Look const& look, float x, Shown const& shown, Colour color) {
	static constexpr char const* kWords[] = {"OFF", "I", "II", "FAST"};
	int const now = cellOf(shown.place, shown.choices), preset = cellOf(shown.preset, shown.choices);
	for (int k = 0; k < std::min(shown.choices, 4); k++) {
		float const y = 210 - float(k) * 33;
		bool const on = k == now;
		pen.box(x - 26, y + 1.5f, 58, 25, kBlack, 3, {}, .35f);
		pen.box(x - 26, y, 58, 25, kButton, 3, {rgb(0x1A1D20), .8f});
		if (on) {
			pen.box(x - 25, y + 1, 56, 23, shown.set ? color : look.bottom, 2, {color, 2});
		}
		pen.text(x + 3, y + 17, kWords[k], Type::Saira, 13, on && shown.set ? rgb(0x14171A) : look.ink, At::Middle, 50,
		         on ? (shown.set ? color : look.bottom) : rgb(0x5B636E));
		if (shown.set && k == preset) {
			pen.shape(triangle({x - 28, y + 12.5f}, 90, 7, 4), look.mark);
		}
	}
}

/// The 303's WAVE: two fields with the wave drawn, and a lever.
void drawSwitch(Pen& pen, Look const& look, float x, float middle, Shown const& shown) {
	int const now = cellOf(shown.place, shown.choices), preset = cellOf(shown.preset, shown.choices);
	for (int k = 0; k < 2; k++) {
		float const y = middle + 19 - float(k) * 38;
		bool const on = k == now;
		pen.box(x - 34, y - 13, 32, 26, on ? Fill(shown.set ? look.band : look.track) : Fill(), 2, {on ? look.band : look.edge, on ? 2.0f : 1.0f});
		juce::Path wave;
		float const left = x - 24.5f;
		wave.startNewSubPath(left, y + 5);
		for (auto const& [dx, dy] : k == 0 ? std::vector<std::pair<float, float>>{{12, -5}, {12, 5}}
		                                   : std::vector<std::pair<float, float>>{{0, -5}, {7, -5}, {7, 5}, {13, 5}}) {
			wave.lineTo(left + dx, y + dy);
		}
		pen.shape(wave, {}, {on && shown.set ? kWhite : look.ink, 1.8f});
		if (shown.set && k == preset) {
			pen.shape(triangle({x - 36, y}, 90, 7, 4), look.mark);
		}
	}
	pen.box(x + 6, middle - 34, 20, 68, rgb(0x2A2C2E), 3, {rgb(0x77797A), 1});
	float const y = now == 1 ? middle - 31 : middle;
	pen.box(x + 8, y, 16, 31, kLever, 2, {rgb(0x0A0A0A), .8f});
	for (int j = 0; j < 4; j++) {
		pen.line(x + 10, y + 9 + 4.5f * float(j), x + 22, y + 9 + 4.5f * float(j), rgb(0x9DA0A2), 1.2f);
	}
}

juce::Path fluted(float outer, float inner, int points, float first) {
	juce::Path path;
	for (int i = 0; i < points; i++) {
		auto const at = polar(0, 0, i % 2 != 0 ? outer : inner, first + float(i) * 360.0f / float(points));
		i == 0 ? path.startNewSubPath(at) : path.lineTo(at);
	}
	path.closeSubPath();
	return path;
}

void drawDial(Pen& pen, int synth, Look const& look, float x, float y, float place) {
	juce::Graphics::ScopedSaveState const kept(pen.g);
	pen.g.addTransform(juce::AffineTransform::scale(look.scale).translated(x, y));
	float const a = angleOf(place);
	switch (synth) {
	case k303:
		pen.disc(1, 2.5f, 25, kBlack, {}, .25f);
		pen.shape(fluted(25, 23.2f, 48, 0), rgb(0x2A2C2E));
		pen.disc(0, 0, 20.5f, kKnob303, {rgb(0x111111), .8f});
		pen.line(polar(0, 0, 7, a), polar(0, 0, 24, a), look.pointer, 3);
		break;
	case kMini:
		pen.disc(0, 2.5f, 28, kBlack, {}, .5f);
		pen.disc(0, 0, 28, kSkirt, {rgb(0x5A5854), .8f});
		pen.line(polar(0, 0, 20, a), polar(0, 0, 27.5f, a), look.pointer, 2.6f);
		pen.shape(fluted(19.5f, 18, 40, a), kKnobCap, {kBlack, .6f});
		pen.disc(0, 0, 12.5f, kAluminum, {rgb(0x6E6E6C), .7f});
		break;
	case kDrum:
		pen.disc(0, 2.5f, 28, kBlack, {}, .35f);
		pen.disc(0, 0, 28, kChrome, {rgb(0x3B3F43), .7f});
		for (int k = 0; k < 8; k++) {
			auto const lug = polar(0, 0, 25.6f, 22.5f + 45 * float(k));
			pen.disc(lug.x, lug.y, 2, rgb(0xF4F6F7), {rgb(0x3B3F43), .8f});
		}
		pen.disc(0, 0, 22.5f, kHead, {rgb(0x6B5A44), .8f});
		pen.line(polar(0, 0, 6, a), polar(0, 0, 22, a), look.pointer, 3.2f);
		pen.disc(0, 0, 5, look.pointer);
		break;
	case kRxl: {
		pen.disc(0, 2.5f, 28, kBlack, {}, .4f);
		pen.disc(0, 0, 28, kCymbal, {rgb(0x5D3D12), .8f});
		for (float const from : {35.0f, 215.0f}) {
			juce::Path glint;
			glint.addPieSegment(-28, -28, 56, 56, juce::degreesToRadians(from), juce::degreesToRadians(from + 34), 0);
			pen.shape(glint, rgb(0xFFF6D8), {}, .28f);
		}
		for (float const radius : {12.0f, 15.0f, 18.0f, 21.0f, 24.0f}) {
			pen.disc(0, 0, radius, {}, {rgb(0x6B4816), .6f}, .75f);
		}
		pen.line(polar(0, 0, 9, a), polar(0, 0, 27.5f, a), rgb(0xFFF6D8), 5);
		pen.line(polar(0, 0, 9, a), polar(0, 0, 27.5f, a), look.pointer, 3);
		pen.disc(0, 0, 8, kBell, {rgb(0x5D3D12), .8f});
		pen.disc(0, 0, 2, rgb(0x1B0F02));
		break;
	}
	default: {
		pen.disc(0, 0, 28, kPaper, {look.ink, 1.2f});
		pen.disc(0, 0, 15, {}, {look.dim, .6f});
		for (int k = 0; k <= 30; k++) {
			float const tick = angleOf(float(k) / 30);
			pen.line(polar(0, 0, 28, tick), polar(0, 0, k % 15 == 0 ? 23.5f : 25.5f, tick), look.ink, .7f);
		}
		juce::Path needle;
		needle.startNewSubPath(polar(0, 0, 27, a));
		needle.lineTo(polar(0, 0, 4, a + 90));
		needle.lineTo(polar(0, 0, 9, a + 180));
		needle.lineTo(polar(0, 0, 4, a - 90));
		needle.closeSubPath();
		pen.shape(needle, look.pointer);
		pen.disc(0, 0, 1.6f, rgb(0xF6FAEF));
	}
	}
}

/// M24's MODEL: the map, small.
void drawSmallMap(Pen& pen, Look const& look, float x, float middle, Shown const& shown, MapShown const& map) {
	float const left = x - 34, top = middle - 34;
	pen.box(left - 2, top - 6, 72, 68, kMapPaper, 2, {look.ink, 1.2f});
	for (int k = 0; k < int(map.cells.size()); k++) {
		float const cx = left + 1.5f + float(map.cells[size_t(k)].column) * 8.3f, cy = top + float(map.cells[size_t(k)].row) * 14;
		if (k == map.now) {
			shown.set ? pen.box(cx - 1, cy - 1, 8.6f, 13, look.band, 1) : pen.box(cx, cy, 6.6f, 11, kMapPaper, 1, {look.band, 2});
		}
		else if (shown.set && k == map.preset) {
			pen.box(cx, cy, 6.6f, 11, kMapPaper, 1, {look.ink, 1.6f});
		}
		else {
			pen.box(cx, cy, 6.6f, 11, rgb(0x9DB08F), 1);
		}
	}
	juce::Path arrow;
	arrow.addTriangle(x - 5, middle + 34, x + 5, middle + 34, x, middle + 40);
	pen.shape(arrow, look.ink);
}

/// The synth's text: one line, or two where both of its parts have a colon.
void drawValue(Pen& pen, Look const& look, float x, Shown const& shown, bool dragged) {
	bool const strip = look.hasStrip();
	Colour const dim = strip ? look.stripDim : look.dim, ink = shown.idle ? dim : strip ? look.stripInk : look.ink, on = look.underValue();
	auto const parts = juce::StringArray::fromTokens(utf8(shown.text), " ", "");
	if (parts.size() == 2 && parts[0].containsChar(':') && parts[1].containsChar(':')) {
		for (int k = 0; k < 2; k++) {
			auto const word = parts[k].upToFirstOccurrenceOf(":", false, false);
			float const y = look.value + (k == 0 ? -5.0f : 12.0f), split = x + (word.length() > 1 ? 12.0f : -4.0f);
			pen.text(split - 3, y, word, Type::SemiBold, 15, dim, At::Right, 60, on);
			pen.text(split + 2, y, parts[k].fromFirstOccurrenceOf(":", false, false), Type::Bold, dragged ? 17.0f : 15.0f, ink, At::Left, 40, on);
		}
		return;
	}
	bool const large = dragged && widthOf(utf8(shown.text), font(Type::Bold, 22)) <= 86;
	pen.text(x, look.value + (large ? .5f : 0), utf8(shown.text), Type::Bold, large ? 22.0f : 19.0f, ink, At::Middle, 86, on);
}

juce::Path contour(float x, float y, float radius, float shift) {
	juce::Path path;
	for (int i = 0; i < 72; i++) {
		float const t = 2 * juce::MathConstants<float>::pi * float(i) / 72;
		float const r = radius * (1 + .13f * std::sin(2 * t + shift) + .07f * std::sin(3 * t - 1.7f * shift) + .03f * std::sin(5 * t + shift));
		juce::Point<float> const at(x + 1.55f * r * std::cos(t), y + r * std::sin(t));
		i == 0 ? path.startNewSubPath(at) : path.lineTo(at);
	}
	path.closeSubPath();
	return path;
}

void drawHeading(Pen& pen, Look const& look, int first, int count, juce::String const& words, Colour color) {
	float const left = kFirstColumn + kColumn * float(first) + 4, right = kFirstColumn + kColumn * float(first + count) - 4;
	pen.text(left, 69, words, look.type, 14, color, At::Left, kColumn * float(count) - 10, look.bottom.getPerceivedBrightness() > .5f ? look.bottom : look.top);
	pen.line(left, 75, right, 75, color, 1.4f);
}
} // namespace

bool operator==(MapShown::Cell const& a, MapShown::Cell const& b) {
	return a.column == b.column && a.row == b.row;
}

std::string asHeading(std::string const& name) {
	auto words = juce::StringArray::fromTokens(utf8(name), " ", "");
	for (int i = 0; i < words.size(); i++) {
		if (words[i] != "FM") {
			words.set(i, i == 0 ? words[i].substring(0, 1) + words[i].substring(1).toLowerCase() : words[i].toLowerCase());
		}
	}
	return words.joinIntoString(" ").toStdString();
}

Look const& lookOf(int synth) {
	Colour const none;
	static Look const all[] = {
	    {rgb(0x3A404A), rgb(0x2B3037), rgb(0xF1F4F6), rgb(0xAEB6C0), rgb(0x7FD9D3), rgb(0x7FD9D3), rgb(0x171A1E), none, rgb(0x9AA3AE), kWhite, kWhite,
	     none, none, none, Type::Saira, 95, 172, 263, 299, 1,
	     {{0, 3, "Filter", 0}, {3, 3, "Loudness", 1}, {6, 2, "Mix and chorus", 2}}, {rgb(0x7FD9D3), rgb(0xF29CB7), rgb(0xF3D07A)}, rgb(0x2B3037)},
	    {rgb(0xD6D7D5), rgb(0xBCBEBC), rgb(0x1B1C1D), rgb(0x4A4D50), rgb(0x1B1C1D), rgb(0xB3261A), rgb(0xF2F3F1), rgb(0x7C807E), rgb(0x2A2C2E),
	     rgb(0x1B1C1D), kWhite, rgb(0x1D1E1F), rgb(0xF6F3EC), rgb(0xB5B3AE), Type::SemiBold, 87, 153, 251, 281, .98f, {}, {}, kWhite},
	    {rgb(0x232221), rgb(0x121211), rgb(0xF5F1E8), rgb(0xB5AFA3), rgb(0xF5F1E8), rgb(0x6FB2EA), rgb(0x4A4844), none, rgb(0xD8D2C5), rgb(0xF5F1E8),
	     kWhite, none, none, none, Type::Jost, 97, 169, 256, 294, 1.12f, {{0, 3, "Filter", 0}, {3, 3, "Filter contour", 0}}, {rgb(0xF5F1E8)}, rgb(0x121211)},
	    {rgb(0x8A2730), rgb(0x5E1720), rgb(0xFBF3E4), rgb(0xE3C3BB), rgb(0xFBF3E4), rgb(0xF6C65B), rgb(0x3A0D13), none, rgb(0xE9D8C4), rgb(0xFBF3E4),
	     rgb(0x2A1A14), none, none, none, Type::Bold, 97, 169, 256, 294, 1.1f, {{0, 4, "Tone", 0}, {4, 2, "Noise", 0}, {6, 2, "Together", 0}},
	     {rgb(0xFBF3E4)}, rgb(0x5E1720)},
	    {rgb(0x154353), rgb(0x0C2B37), rgb(0xEAF6F8), rgb(0xA3C2CA), rgb(0x8CE3EC), rgb(0x8CE3EC), rgb(0x061920), none, rgb(0x8FB3BC), rgb(0xEAF6F8),
	     rgb(0x1B0F02), none, none, none, Type::Chakra, 97, 169, 256, 294, 1.12f, {}, {rgb(0x8CE3EC)}, rgb(0x0C2B37)},
	    {rgb(0xD3E0C2), rgb(0xBFD0AC), rgb(0x16251B), rgb(0x3C4F41), rgb(0x16251B), rgb(0xA3123F), rgb(0xF0F6E6), rgb(0x6F8468), rgb(0x3C4F41),
	     rgb(0x16251B), rgb(0x16251B), none, none, none, Type::SemiBold, 97, 169, 256, 294, 1.08f, {}, {rgb(0x16251B)}, kWhite},
	};
	return all[std::clamp(synth, 0, 5)];
}

int cellOf(float place, int choices) {
	return std::clamp(int(place * float(choices)), 0, std::max(choices - 1, 0));
}
float placeOfCell(int cell, int choices) {
	return (float(std::clamp(cell, 0, choices - 1)) + .5f) / float(choices);
}

std::vector<MapShown::Cell> cellsOf(std::vector<Place> const& map) {
	std::vector<MapShown::Cell> cells;
	int column = -1, row = 0;
	for (size_t i = 0; i < map.size(); i++) {
		bool const next = i == 0 || map[i].group != map[i - 1].group;
		column += next;
		row = next ? 0 : row + 1;
		cells.push_back({column, row});
	}
	return cells;
}

void drawPanel(Pen& pen, int synth, Headings const& says) {
	Look const& look = lookOf(synth);
	pen.box(0, kRail, kWidth, kStrip - kRail, Fill(Kind::Down, {{0, look.top}, {1, look.bottom}}));
	switch (synth) {
	case kFm:
		for (int k = 0; k < 3; k++) {
			pen.box(0, 316 + float(k) * 4, kWidth, 2, look.accents[size_t(k)]);
		}
		break;
	case k303:
		pen.box(0, 212, kWidth, 78, look.strip);
		pen.box(0, 212, kWidth, 1.2f, rgb(0x6E7070));
		for (auto const& [y, color] : std::vector<std::pair<float, uint32_t>>{{290.5f, 0xF2F3F1}, {54.5f, 0xEDEEEC}, {53.5f, 0x8E9190}, {325.5f, 0x8E9190}, {326.5f, 0xEDEEEC}}) {
			pen.line(0, y, kWidth, y, rgb(color));
		}
		for (float const y : {302.0f, 308.0f, 314.0f}) {
			pen.line(0, y, kWidth, y, rgb(0x9FA2A0), 1.2f);
			pen.line(0, y + 1.2f, kWidth, y + 1.2f, rgb(0xDADBD9), 1);
		}
		break;
	case kMini:
		for (float const x : {0.0f, kWidth - 9}) {
			pen.box(x, kRail, 9, kStrip - kRail, kWood);
			for (int j = 0; j < 3; j++) {
				float const at = x + 2.2f * float(j);
				juce::Path grain;
				grain.startNewSubPath(at + 1.5f, kRail);
				grain.cubicTo(at + 3, 130, at + .4f, 220, at + 2, kStrip);
				pen.shape(grain, {}, {rgb(0x3A1F0F), .6f}, .6f);
			}
		}
		pen.box(0, 316, kWidth, 16, kWoodFoot);
		for (int j = 0; j < 4; j++) {
			float const y = 3.4f * float(j);
			juce::Path grain;
			grain.startNewSubPath(0, 319 + y);
			grain.cubicTo(180, 316.5f + y, 420, 322 + 3.2f * float(j), 720, 318.5f + y);
			pen.shape(grain, {}, {rgb(0x3A1F0F), .7f}, .55f);
		}
		pen.line(9, 316, kWidth - 9, 316, kBlack, 1.2f);
		break;
	case kDrum: {
		pen.box(kFirstColumn + 4, 76, 4 * kColumn - 8, 230, kBlack, 0, {}, .10f);
		int64_t random = 7; // the same speckles each time
		auto const next = [&] { return random = random * 16807 % 2147483647; };
		for (int i = 0; i < 420; i++) {
			float const x = kFirstColumn + 4 * kColumn + 4 + float(next() % int64_t(2 * kColumn - 8));
			pen.disc(x, 82 + float(next() % 220), .9f, rgb(0xFBF3E4), {}, .16f);
		}
		pen.box(0, 314, kWidth, 7, kChrome);
		for (int i = 0; i < kKnobs; i++) {
			pen.box(middleOf(i) - 7, 310, 14, 15, kChrome, 2, {rgb(0x3B3F43), .7f});
			pen.disc(middleOf(i), 317.5f, 2.4f, rgb(0x3B3F43));
		}
		break;
	}
	case kRxl: {
		for (int j = 0; j < 7; j++) {
			pen.line(0, 312 + 3 * float(j), kWidth, 312 + 3 * float(j), rgb(0x0A2029), 1.2f);
		}
		char const* const what = says.sideBySide          ? "Two oscillators side by side"
		                         : says.type == "TONE"  ? "One oscillator, swept and bent by a second"
		                         : says.type == "SNARE" ? "Filtered noise and a swept oscillator"
		                                                  : "One oscillator bent by two others";
		pen.text(kFirstColumn + 4, 69, utf8(says.type), look.type, 14, look.head, At::Left, 78, look.top);
		pen.text(kFirstColumn + 4 + kColumn, 69, what, Type::Medium, 13.5f, look.dim, At::Left, 300, look.top);
		pen.line(kFirstColumn + 4, 75, kWidth - kFirstColumn - 4, 75, look.head, 1.4f);
		break;
	}
	default: {
		juce::Graphics::ScopedSaveState const kept(pen.g);
		pen.g.reduceClipRegion(0, int(kRail), int(kWidth), int(kStrip - kRail));
		for (int k = 0; k < 9; k++) {
			pen.shape(contour(190, 235, 26 + 21 * float(k), .5f + .06f * float(k)), {}, {look.ink, .8f}, .14f);
		}
		for (int k = 0; k < 8; k++) {
			pen.shape(contour(596, 120, 18 + 19 * float(k), 2 + .07f * float(k)), {}, {look.ink, .8f}, .14f);
		}
	}
	}
	for (auto const& heading : look.headings) {
		drawHeading(pen, look, heading.first, heading.count, heading.words, look.accents[size_t(heading.color)]);
	}
	if (synth == kM24) {
		drawHeading(pen, look, 1, 3, utf8(asHeading(says.model)), look.head);
		drawHeading(pen, look, 4, says.isDrum ? 1 : 3, says.isDrum ? "Tuning" : "Envelope", look.head);
		if (says.hasSecond) {
			drawHeading(pen, look, 7, 1, "2nd output", look.head);
		}
	}
}

void drawControl(Pen& pen, int synth, int column, float x, Shown const& shown, Touch const& touch, MapShown const* map) {
	Look const& look = lookOf(synth);
	if (shown.name.empty()) {
		if (synth == kM24) {
			pen.line(x - 5, look.control, x + 5, look.control, look.dim);
			pen.line(x, look.control - 5, x, look.control + 5, look.dim);
		}
		return;
	}
	bool const strip = look.hasStrip();
	float const foot = look.tag + 6;
	if (touch.hover) {
		pen.box(x - 42.5f, look.name - 15, 85, foot - look.name + 15, look.ink, 4, {}, .09f);
		if (strip) {
			pen.box(x - 42.5f, 213, 85, foot - 213, look.stripInk, 0, {}, .12f);
		}
	}
	if (touch.dragged) {
		pen.box(x - 41, look.name - 13.5f, 82, 19, look.ink, 2);
		pen.text(x, look.name + .5f, utf8(shown.name), look.type, 13.5f, look.bottom, At::Middle, 80, look.ink);
	}
	else {
		pen.text(x, look.name, utf8(shown.name), look.type, 13.5f, shown.idle ? look.dim : look.ink, At::Middle, 84, look.bottom);
	}

	if (shown.idle) {
		pen.g.beginTransparencyLayer(.42f);
	}
	if (synth == kFm) {
		Colour const color = look.accents[column < 3 ? 0 : column < 6 ? 1 : 2];
		shown.choices > 0 ? drawButtons(pen, look, x, shown, color) : drawFader(pen, look, x, shown, color);
	}
	else if (synth == k303 && shown.choices > 0) {
		drawSwitch(pen, look, x, look.control, shown);
	}
	else if (map != nullptr) {
		drawSmallMap(pen, look, x, look.control, shown, *map);
	}
	else {
		drawScale(pen, look, x, look.control, shown);
		drawDial(pen, synth, look, x, look.control, shown.place);
	}
	if (shown.idle) {
		pen.g.endTransparencyLayer();
	}

	drawValue(pen, look, x, shown, touch.dragged);
	Colour const on = look.underValue();
	if (shown.idle) {
		pen.text(x, look.tag, utf8(shown.why), Type::SemiBold, 12, strip ? look.stripDim : look.dim, At::Middle, 84, on);
	}
	else if (shown.automated) {
		Colour const plate = strip ? look.stripInk : look.ink;
		pen.box(x - 20, look.tag - 11, 40, 15, plate, 2);
		pen.text(x, look.tag + .8f, "AUTO", Type::Bold, 12, on, At::Middle, 36, plate);
	}
	else if (map != nullptr) {
		pen.text(x, look.tag - 20, utf8(asHeading(map->group)), Type::SemiBold, 13, look.dim, At::Middle, 84, look.bottom);
	}
	if (touch.focused) {
		pen.box(x - 42, look.name - 15, 84, foot - look.name + 15, {}, 4, {look.ink, 2});
		pen.box(x - 40.5f, look.name - 13.5f, 81, foot - look.name + 12, {}, 3, {look.inner, 1});
	}
}

juce::Rectangle<float> mapCell(MapShown::Cell cell) {
	return {kFirstColumn + kColumn * float(cell.column) + 3, 92 + float(cell.row) * 52, 81, 46};
}

void drawMap(Pen& pen, std::vector<Place> const& map, int now, int hot) {
	Look const& look = lookOf(kM24);
	pen.box(0, 54, kWidth, 256, look.top);
	pen.line(0, 310, kWidth, 310, look.ink, 1.2f);
	auto const cells = cellsOf(map);
	for (size_t k = 0; k < map.size(); k++) {
		auto const& cell = cells[k];
		if (cell.row == 0) {
			float const left = kFirstColumn + kColumn * float(cell.column) + 4;
			pen.text(left, 76, utf8(asHeading(map[k].group)), Type::SemiBold, 14, look.ink, At::Left, 80, look.bottom);
			pen.line(left, 83, left + 79, 83, look.ink, 1.2f);
		}
		auto const box = mapCell(cell);
		bool const on = int(k) == now;
		pen.box(box.getX(), box.getY(), box.getWidth(), box.getHeight(), on ? look.band : kMapPaper, 2, {on ? look.band : look.dim, 1});
		if (int(k) == hot) {
			pen.box(box.getX() + 1.5f, box.getY() + 1.5f, 78, 43, {}, 1, {on ? kWhite : look.ink, 3});
		}
		pen.text(box.getX() + 40.5f, box.getY() + 28, utf8(map[k].name), Type::SemiBold, 14, on ? kWhite : look.ink, At::Middle, 74, on ? look.band : kMapPaper);
	}
}

} // namespace deluq
