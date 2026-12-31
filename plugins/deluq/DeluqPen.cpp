#include "DeluqPen.h"
#include "DeluqFonts.h"
#include <algorithm>
#include <cmath>

namespace deluq {
namespace {
struct Fonts final : juce::DeletedAtShutdown {
	std::array<juce::Typeface::Ptr, 6> all;
	Fonts() {
		using namespace deluq_fonts;
		auto const load = [](char const* data, int size) { return juce::Typeface::createSystemTypefaceFor(data, size_t(size)); };
		all = {load(BarlowSemiCondensedMedium_ttf, BarlowSemiCondensedMedium_ttfSize),
		       load(BarlowSemiCondensedSemiBold_ttf, BarlowSemiCondensedSemiBold_ttfSize),
		       load(BarlowSemiCondensedBold_ttf, BarlowSemiCondensedBold_ttfSize),
		       load(SairaSemiCondensedSemiBold_ttf, SairaSemiCondensedSemiBold_ttfSize), load(JostSemiBold_ttf, JostSemiBold_ttfSize),
		       load(ChakraPetchSemiBold_ttf, ChakraPetchSemiBold_ttfSize)};
	}
	~Fonts() override { clearSingletonInstance(); }
	JUCE_DECLARE_SINGLETON_INLINE(Fonts, false)
};

thread_local TextNotes* notes = nullptr;

float radians(float degrees) {
	return degrees * juce::MathConstants<float>::pi / 180.0f;
}
} // namespace

juce::Font font(Type type, float size) {
	return juce::FontOptions(Fonts::getInstance()->all[size_t(type)]).withPointHeight(size);
}
float widthOf(juce::String const& text, juce::Font const& font) {
	return juce::GlyphArrangement::getStringWidth(font, text);
}
juce::String fitted(juce::String const& text, juce::Font const& font, float width) {
	if (widthOf(text, font) <= width) {
		return text;
	}
	auto const dots = juce::String::fromUTF8("\xe2\x80\xa6");
	for (int length = text.length() - 1; length > 0; length--) {
		auto const shorter = text.substring(0, length).trimEnd() + dots;
		if (widthOf(shorter, font) <= width) {
			return shorter;
		}
	}
	return dots;
}

float contrast(Colour a, Colour b) {
	auto const light = [](Colour color) {
		auto const part = [](float v) { return v <= 0.03928f ? v / 12.92f : std::pow((v + 0.055f) / 1.055f, 2.4f); };
		return 0.2126f * part(color.getFloatRed()) + 0.7152f * part(color.getFloatGreen()) + 0.0722f * part(color.getFloatBlue());
	};
	auto const [less, more] = std::minmax({light(a), light(b)});
	return (more + 0.05f) / (less + 0.05f);
}

TextNotes::TextNotes() {
	notes = this;
}
TextNotes::~TextNotes() {
	notes = nullptr;
}

Pen::Pen(juce::Graphics& graphics, juce::Point<float> origin) : g(graphics), origin_(origin) {
	g.addTransform(juce::AffineTransform::translation(-origin.x, -origin.y));
}

void Pen::shape(juce::Path const& path, Fill const& fill, Line line, float opacity) {
	if (fill.kind == Fill::Kind::Plain) {
		g.setColour(fill.stops[0].second.withMultipliedAlpha(opacity));
		g.fillPath(path);
	}
	else if (fill.kind != Fill::Kind::None) {
		auto const box = path.getBounds();
		juce::Point<float> from = box.getTopLeft(), to = fill.kind == Fill::Kind::Down ? box.getBottomLeft() : box.getTopRight();
		if (fill.kind == Fill::Kind::Round) { // lit from the upper left
			from = {box.getX() + 0.35f * box.getWidth(), box.getY() + 0.3f * box.getHeight()};
			to = from.translated(0.85f * box.getWidth(), 0);
		}
		juce::ColourGradient gradient(fill.stops.front().second, from, fill.stops.back().second, to, fill.kind == Fill::Kind::Round);
		for (auto const& [at, color] : fill.stops) {
			gradient.addColour(at, color);
		}
		gradient.multiplyOpacity(opacity);
		g.setGradientFill(gradient);
		g.fillPath(path);
	}
	if (line.width > 0) {
		g.setColour(line.color.withMultipliedAlpha(opacity));
		g.strokePath(path, juce::PathStrokeType(line.width, juce::PathStrokeType::curved));
	}
}

void Pen::box(float x, float y, float w, float h, Fill const& fill, float corner, Line line, float opacity) {
	juce::Path path;
	if (corner > 0) {
		path.addRoundedRectangle(x, y, w, h, corner);
	}
	else {
		path.addRectangle(x, y, w, h);
	}
	shape(path, fill, line, opacity);
}
void Pen::disc(float x, float y, float radius, Fill const& fill, Line line, float opacity) {
	juce::Path path;
	path.addEllipse(x - radius, y - radius, 2 * radius, 2 * radius);
	shape(path, fill, line, opacity);
}
void Pen::line(float x1, float y1, float x2, float y2, Colour color, float width, float opacity) {
	g.setColour(color.withMultipliedAlpha(opacity));
	g.drawLine(x1, y1, x2, y2, width);
}
void Pen::line(juce::Point<float> from, juce::Point<float> to, Colour color, float width) {
	line(from.x, from.y, to.x, to.y, color, width);
}

void Pen::text(float x, float y, juce::String const& text, Type type, float size, Colour color, At at, float room, Colour on) {
	auto const its = font(type, size);
	float const width = widthOf(text, its);
	float const left = at == At::Left ? x : at == At::Middle ? x - width / 2 : x - width;
	juce::GlyphArrangement glyphs;
	glyphs.addLineOfText(its, text, left, y);
	g.setColour(color);
	glyphs.draw(g);
	if (notes != nullptr && text.isNotEmpty()) {
		notes->all.push_back({text, {left, y - size, width, size * 1.2f}, room, size, type, color, on});
	}
}

juce::Point<float> polar(float x, float y, float radius, float degrees) {
	return {x + radius * std::sin(radians(degrees)), y - radius * std::cos(radians(degrees))};
}
juce::Path ring(float x, float y, float inner, float outer, float from, float to) {
	juce::Path path;
	path.addCentredArc(x, y, outer, outer, 0, radians(from), radians(to), true);
	path.addCentredArc(x, y, inner, inner, 0, radians(to), radians(from), false);
	path.closeSubPath();
	return path;
}
juce::Path triangle(juce::Point<float> tip, float degrees, float size, float half) {
	auto const base = polar(tip.x, tip.y, size, degrees + 180);
	juce::Path path;
	path.addTriangle(tip, polar(base.x, base.y, half, degrees - 90), polar(base.x, base.y, half, degrees + 90));
	return path;
}

} // namespace deluq
