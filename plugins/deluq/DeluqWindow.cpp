#include "DeluqWindow.h"
#include "DeluqPresetList.h"
#include <algorithm>
#include <cmath>

#ifndef DELUQ_VERSION
#define DELUQ_VERSION "0"
#endif

namespace deluq {
namespace {
using At = Pen::At;
using FrameKind = FrameButton::Kind;

struct Frame {
	Colour const back{0xff26282b}, raised{0xff3a3d42}, lighter{0xff4a4e54}, ink{0xfff2f3f4}, dim{0xffb4b8be}, line{0xff5a5f66}, menu{0xff1c1e20},
	    warning{0xfff4b740}, warningInk{0xff1d1400}, off{0xff83888f};
} const kFrame;

constexpr uint32_t kModelRests = 500; ///< ms without a notch: the move of MODEL has ended
constexpr int kSizes[] = {100, 125, 150, 175, 200};
constexpr float kRow = 23, kMargin = 6;
juce::String const kPercent = " %";

juce::Rectangle<float> boundsOf(FrameKind kind, int synth) {
	switch (kind) {
	case FrameKind::Tab:
		return synth == 0 ? juce::Rectangle<float>(70, 9, 59, 39) : juce::Rectangle<float>(129 + 47 * float(synth - 1), 9, 47, 39);
	case FrameKind::Previous:
		return {376, 11, 23, 28};
	case FrameKind::Next:
		return {400, 11, 23, 28};
	case FrameKind::Preset:
		return {427, 11, 207, 28};
	case FrameKind::Load:
		return {639, 11, 71, 28};
	case FrameKind::PutBack:
		return {552, 335.5f, 74, 21};
	case FrameKind::Cross:
		return {692, 335, 22, 22};
	case FrameKind::Size:
		return {632, 335, 44, 22};
	case FrameKind::About:
		break;
	}
	return {677, 335, 36, 22};
}

juce::PropertiesFile settings() {
	juce::PropertiesFile::Options options;
	options.applicationName = "DeluQ";
	options.filenameSuffix = "settings";
	options.folderName = "DeluQ";
	options.osxLibrarySubFolder = "Application Support";
	return juce::PropertiesFile(options);
}
juce::File lastFolder() {
	auto const path = settings().getValue("folder");
	return juce::File::isAbsolutePath(path) && juce::File(path).isDirectory() ? juce::File(path) : juce::File();
}
void keepFolder(juce::File const& file) {
	auto kept = settings();
	kept.setValue("folder", file.getParentDirectory().getFullPathName());
	kept.saveIfNeeded();
}
bool isPreset(juce::String const& file) {
	return file.endsWithIgnoreCase(".xml");
}

/// The screen reader's name and state of a part, asked anew each time.
class Handler final : public juce::AccessibilityHandler {
public:
	Handler(Part& part, juce::AccessibilityRole role, juce::AccessibilityActions actions, Interfaces interfaces = {})
	    : AccessibilityHandler(part, role, std::move(actions), std::move(interfaces)), part_(part) {}
	juce::String getTitle() const override { return part_.spoken(); }
	juce::String getDescription() const override {
		auto const* const control = dynamic_cast<Control const*>(&part_);
		return control != nullptr ? control->spokenState() : juce::String();
	}
	juce::String getHelp() const override { return part_.help({.keys = true}); }

private:
	Part& part_;
};
class ControlValue final : public juce::AccessibilityValueInterface {
public:
	explicit ControlValue(Control& control) : control_(control) {}
	bool isReadOnly() const override { return control_.shown().idle; }
	double getCurrentValue() const override { return control_.shown().place; }
	juce::String getCurrentValueAsString() const override { return utf8(control_.shown().text); }
	void setValue(double value) override { control_.moveTo(float(value)); }
	void setValueAsString(juce::String const&) override {}
	AccessibleValueRange getRange() const override { return {{0.0, 1.0}, control_.shown().choices > 1 ? 1.0 / control_.shown().choices : 0.01}; }

private:
	Control& control_;
};
} // namespace

// ---- a part

Part::Part(Window& window) : window_(window) {
	setWantsKeyboardFocus(true);
	setMouseClickGrabsKeyboardFocus(false);
}
void Part::mouseEnter(juce::MouseEvent const&) {
	window_.hover(this);
}
void Part::mouseExit(juce::MouseEvent const&) {
	window_.unhover(this);
}
void Part::focusGained(FocusChangeType) {
	window_.focusCame(this);
}
void Part::focusLost(FocusChangeType) {
	window_.focusWent(this);
}
bool Part::isHovered() const {
	return window_.hovered() == this;
}
bool Part::isFocused() const {
	return window_.focused() == this;
}
void Part::paint(juce::Graphics& g) {
	Pen pen(g, getPosition().toFloat());
	draw(pen);
}

// ---- the frame's buttons

FrameButton::FrameButton(Window& window, Kind its, int itsSynth) : Part(window), kind(its), synth(itsSynth) {
	// A pixel more on each side for the lines that lie on the edge
	setBounds(boundsOf(kind, synth).expanded(1).getSmallestIntegerContainer());
}

void FrameButton::draw(Pen& pen) {
	auto const box = boundsOf(kind, synth);
	float const x = box.getX(), y = box.getY(), w = box.getWidth(), h = box.getHeight();
	bool const off = !isEnabled(), hover = isHovered() && !off, focused = isFocused();
	bool const isOpen = kind == Kind::Preset && window_.overlay().kind() == Overlay::Kind::Presets;
	bool const swapped = down_ || isOpen;
	Colour const fill = swapped ? kFrame.ink : hover ? kFrame.lighter : kFrame.raised, ink = swapped ? kFrame.back : kFrame.ink;
	switch (kind) {
	case Kind::Tab: {
		bool const chosen = window_.synth() == synth;
		Look const& look = lookOf(synth);
		Colour color = kFrame.ink, on = kFrame.back;
		if (chosen) {
			juce::Path tab;
			tab.startNewSubPath(x, kRail);
			tab.lineTo(x, 13);
			tab.quadraticTo(x, 9, x + 4, 9);
			tab.lineTo(x + w - 4, 9);
			tab.quadraticTo(x + w, 9, x + w, 13);
			tab.lineTo(x + w, kRail);
			pen.shape(tab, look.top, {kFrame.line, 1});
			pen.box(x + 6, 9, w - 12, 3, look.band);
			color = look.ink;
			on = look.top;
		}
		else if (down_ || hover) {
			pen.box(x + 1, 13, w - 2, 30, down_ ? kFrame.ink : kFrame.raised, 3);
			color = down_ ? kFrame.back : kFrame.ink;
			on = down_ ? kFrame.ink : kFrame.raised;
		}
		pen.text(x + w / 2, 32, synthName(synth), Type::SemiBold, 15, color, At::Middle, w - 4, on);
		if (focused) {
			pen.box(x + 2, 15, w - 4, 27, {}, 3, {chosen ? look.ink : kFrame.ink, 2});
		}
		return;
	}
	case Kind::Previous:
	case Kind::Next: {
		float const way = kind == Kind::Next ? 3.0f : -3.0f;
		pen.box(x, y, w, h, off ? kFrame.raised : fill, 3);
		juce::Path arrow;
		arrow.startNewSubPath(x + 11.5f - way, 19.5f);
		arrow.lineTo(x + 11.5f + way, 25);
		arrow.lineTo(x + 11.5f - way, 30.5f);
		pen.shape(arrow, {}, {off ? kFrame.off : ink, 2});
		break;
	}
	case Kind::Preset: {
		pen.box(x, y, w, h, off ? kFrame.raised : fill, 3);
		Colour const quiet = swapped ? kFrame.back : kFrame.dim, on = off ? kFrame.raised : fill;
		pen.text(436, 30.5f, fitted(window_.presetName(), font(Type::SemiBold, 16), 133), Type::SemiBold, 16, off ? kFrame.dim : ink, At::Left, 133, on);
		pen.text(615, 30, window_.presetCount(), Type::Medium, 13, quiet, At::Right, 44, on);
		juce::Path arrow;
		arrow.addTriangle(620, 22.5f, 628, 22.5f, 624, 28);
		pen.shape(arrow, off ? kFrame.off : quiet);
		break;
	}
	case Kind::Load:
		pen.box(x, y, w, h, fill, 3);
		pen.text(674.5f, 30, utf8("Load file\xe2\x80\xa6"), Type::SemiBold, 13, ink, At::Middle, 60, fill);
		break;
	case Kind::PutBack:
		pen.box(x, y, w, h, down_ ? kFrame.back : hover ? juce::Colours::white : kFrame.ink, 3, down_ ? Line{kFrame.ink, 1} : Line());
		pen.text(589, 350.5f, "Put back", Type::SemiBold, 13.5f, down_ ? kFrame.ink : kFrame.back, At::Middle, 68, down_ ? kFrame.back : kFrame.ink);
		if (focused) {
			pen.box(554, 337.5f, 70, 17, {}, 2, {down_ ? kFrame.ink : kFrame.back, 2});
		}
		return;
	case Kind::Cross: {
		if (focused) {
			pen.box(x, y, w, h, {}, 3, {kFrame.warningInk, 2});
		}
		juce::Path cross;
		cross.startNewSubPath(698, 341);
		cross.lineTo(708, 351);
		cross.startNewSubPath(708, 341);
		cross.lineTo(698, 351);
		pen.shape(cross, {}, {kFrame.warningInk, 2});
		return;
	}
	case Kind::Size:
	case Kind::About: {
		if (swapped || hover) {
			pen.box(x, y, w, h, swapped ? kFrame.ink : kFrame.raised, 3);
		}
		Colour const on = swapped ? kFrame.ink : hover ? kFrame.raised : kFrame.back;
		pen.text(kind == Kind::Size ? 654.0f : 695.0f, 350.5f, kind == Kind::Size ? juce::String(window_.size()) + kPercent : juce::String("About"),
		         Type::Medium, 13, swapped ? kFrame.back : hover ? kFrame.ink : kFrame.dim, At::Middle, w - 2, on);
		break;
	}
	}
	if (focused) {
		pen.box(x + 1, y + 1, w - 2, h - 2, {}, 3, {kFrame.ink, 2});
	}
}

void FrameButton::press() {
	if (!isEnabled()) {
		return;
	}
	auto& window = window_;
	auto& model = window.model;
	switch (kind) {
	case Kind::Tab:
		window.act([&] { model.chooseSynth(synth); });
		break;
	case Kind::Previous:
	case Kind::Next:
		window.act([&] { model.step(kind == Kind::Next ? 1 : -1); });
		break;
	case Kind::Preset:
		window.overlay().open(Overlay::Kind::Presets, isFocused());
		break;
	case Kind::Load:
		window.chooseFile();
		break;
	case Kind::PutBack:
		window.act([&] { model.putBack(); });
		break;
	case Kind::Cross:
		window.act([&] { model.closeRefusal(); });
		break;
	case Kind::Size:
		window.overlay().open(Overlay::Kind::Sizes, isFocused());
		break;
	case Kind::About:
		window.overlay().open(Overlay::Kind::About, isFocused());
		break;
	}
}

void FrameButton::mouseDown(juce::MouseEvent const& e) {
	window_.focus(nullptr);
	if (isEnabled() && e.mods.isLeftButtonDown()) {
		down_ = true;
		repaint();
	}
}
void FrameButton::mouseUp(juce::MouseEvent const& e) {
	if (std::exchange(down_, false)) {
		repaint();
		if (getLocalBounds().contains(e.getPosition())) {
			press();
		}
	}
}

juce::String FrameButton::help(HelpFor how) const {
	auto const& model = window_.model;
	switch (kind) {
	case Kind::Tab: {
		juce::String const name = juce::String(synthName(synth)) + ". ";
		if (synth == window_.synth()) {
			return name + "This is the synth that plays.";
		}
		if (auto const last = model.lastOf(synth)) {
			return name + (how.narrow ? "It comes back" : "Until you close the set it comes back") + " as you left it, with " + utf8(cutName(last->name, 24)) + ".";
		}
		return name + "It starts with " + utf8(presets()[size_t(firstOf(synth))].name) + ".";
	}
	case Kind::Previous:
	case Kind::Next:
		return window_.synth() < 0 ? juce::String()
		                           : (kind == Kind::Next ? "Next: " : "Previous: ") + utf8(presets()[size_t(model.neighbor(kind == Kind::Next ? 1 : -1))].name) + ".";
	case Kind::Preset:
		return window_.synth() < 0 ? juce::String() : "All presets of " + juce::String(synthName(window_.synth())) + ".";
	case Kind::Load:
		return "Loads a preset file. You can also drop one on this window.";
	case Kind::PutBack:
		return model.offer() ? utf8(wordsOf(*model.offer())) : juce::String();
	case Kind::Cross:
		return "Closes the message.";
	case Kind::Size:
		return "The window's size.";
	case Kind::About:
		break;
	}
	return "Version, license and manual.";
}

juce::String FrameButton::spoken() const {
	switch (kind) {
	case Kind::Tab:
		return juce::String(synthName(synth)) + ", synth" + (window_.synth() == synth ? ", chosen" : "");
	case Kind::Previous:
		return "Previous preset";
	case Kind::Next:
		return "Next preset";
	case Kind::Preset: {
		auto const count = window_.presetCount();
		return "Preset, " + window_.presetName() + (count.isEmpty() ? "" : ", " + count);
	}
	case Kind::Load:
		return "Load file";
	case Kind::PutBack:
		return "Put back";
	case Kind::Cross:
		return "Close the message";
	case Kind::Size:
		return "Window size, " + juce::String(window_.size()) + kPercent;
	case Kind::About:
		break;
	}
	return "About";
}

std::unique_ptr<juce::AccessibilityHandler> FrameButton::createAccessibilityHandler() {
	return std::make_unique<Handler>(*this, kind == Kind::Tab ? juce::AccessibilityRole::radioButton : juce::AccessibilityRole::button,
	                                 juce::AccessibilityActions().addAction(juce::AccessibilityActionType::press, [this] { press(); }));
}

// ---- one of the eight

Control::Control(Window& window, int its) : Part(window), knob(its) {
	setBounds(int(kFirstColumn + kColumn * float(knob)), int(kRail), int(kColumn), int(kStrip - kRail));
}

void Control::show(Shown shown, std::optional<MapShown> map) {
	bool const changed = !(shown == shown_ && map == map_);
	bool const isNamed = !shown.name.empty();
	shown_ = std::move(shown);
	map_ = std::move(map);
	setEnabled(isNamed);
	if (changed) {
		repaint();
		if (auto* const handler = getAccessibilityHandler(); handler != nullptr && isFocused()) {
			handler->notifyAccessibilityEvent(juce::AccessibilityEvent::valueChanged);
		}
	}
}

void Control::draw(Pen& pen) {
	if (window_.synth() >= 0) {
		drawControl(pen, window_.synth(), knob, middleOf(knob), shown_,
		            {.hover = isHovered() && !shown_.name.empty(), .dragged = dragging_, .focused = isFocused()}, map_ ? &*map_ : nullptr);
	}
}

juce::String Control::help(HelpFor how) const {
	if (shown_.name.empty() || window_.synth() < 0) {
		return {};
	}
	if (map_) {
		auto const map = window_.model.asked().map();
		return map_->now < int(map.size()) ? utf8(helpOfMap(map[size_t(map_->now)].line, how)) : juce::String();
	}
	return utf8(helpOfControl(window_.synth(), knob, shown_, how));
}
juce::String Control::spoken() const {
	return utf8(spokenName(shown_.name));
}
juce::String Control::spokenState() const {
	if (shown_.idle) {
		return "not in use" + (shown_.why.empty() ? juce::String() : ", " + utf8(shown_.why).toLowerCase());
	}
	return shown_.set ? "set" : "preset's own";
}

void Control::moveTo(float place) {
	if (shown_.idle || shown_.name.empty()) {
		return;
	}
	if (map_) {
		window_.moveModel(window_.model.asked().mapPlace(place));
		return;
	}
	window_.act([&] {
		auto& model = window_.model;
		model.begin(knob);
		model.turn(knob, shown_.choices > 0 ? placeOfCell(cellOf(place, shown_.choices), shown_.choices) : std::clamp(place, 0.0f, 1.0f));
		model.end(knob);
	});
	window_.turned();
}
void Control::move(float by) {
	if (map_) {
		window_.moveModel(std::clamp(map_->now + int(by), 0, int(map_->cells.size()) - 1));
	}
	else if (shown_.choices > 0) {
		moveTo(placeOfCell(cellOf(shown_.place, shown_.choices) + int(by), shown_.choices));
	}
	else {
		moveTo(shown_.place + by / 100);
	}
}

int Control::cellAt(juce::Point<float> at) const {
	if (shown_.choices <= 0) {
		return -1;
	}
	auto const x = at.x + float(getX()) - middleOf(knob), y = at.y + float(getY());
	if (window_.synth() == 0) { // CHORUS' four buttons, the most at the top
		int const cell = int(std::floor((235 - y) / 33));
		return x >= -26 && x <= 32 && cell >= 0 && cell < shown_.choices && 235 - y - 33 * float(cell) <= 25 ? cell : -1;
	}
	float const middle = lookOf(window_.synth()).control;
	if (x >= 6 && x <= 26 && std::abs(y - middle) <= 34) { // the lever changes over
		return 1 - cellOf(shown_.place, 2);
	}
	for (int cell = 0; cell < 2; cell++) {
		if (x >= -34 && x <= -2 && std::abs(y - (middle + 19 - 38 * float(cell))) <= 13) {
			return cell;
		}
	}
	return -1;
}

void Control::mouseDown(juce::MouseEvent const& e) {
	window_.focus(nullptr);
	window_.settle();
	if (shown_.name.empty()) {
		return;
	}
	if (e.mods.isPopupMenu()) {
		showMenu();
		return;
	}
	stale_ = false;
	lastY_ = e.position.y;
	value_ = shown_.place;
	cell_ = map_ ? map_->now : cellOf(shown_.place, shown_.choices);
}

void Control::letSoundGo() {
	stale_ = true;
	if (std::exchange(dragging_, false)) {
		window_.model.end(knob);
		repaint();
	}
}

void Control::startDrag() {
	dragging_ = true;
	window_.model.begin(knob);
	if (map_) {
		window_.showModelPassing(true);
	}
}

void Control::mouseDrag(juce::MouseEvent const& e) {
	if (stale_ || shown_.idle || shown_.name.empty() || e.mods.isPopupMenu()) {
		return;
	}
	float const up = e.mouseDownPosition.y - e.position.y;
	auto& model = window_.model;
	if (map_) {
		if (!dragging_ && std::abs(up) < 4) {
			return;
		}
		int const place = std::clamp(cell_ + int(up / 12), 0, int(map_->cells.size()) - 1);
		if (!dragging_) {
			startDrag();
		}
		if (place != map_->now) {
			model.turn(knob, model.asked().mapValue(place));
		}
	}
	else if (shown_.choices > 0) {
		int const cell = std::clamp(cell_ + int(up / 20), 0, shown_.choices - 1);
		if (cell == cellOf(shown_.place, shown_.choices)) {
			return;
		}
		if (!dragging_) {
			startDrag();
		}
		model.turn(knob, placeOfCell(cell, shown_.choices));
	}
	else {
		float const by = (lastY_ - e.position.y) / 200 * (e.mods.isShiftDown() ? .1f : 1.0f);
		lastY_ = e.position.y;
		if (by == 0) {
			return;
		}
		if (!dragging_) {
			startDrag();
		}
		value_ = std::clamp(value_ + by, 0.0f, 1.0f);
		model.turn(knob, value_);
	}
	window_.turned();
	window_.refresh();
	repaint();
}

void Control::mouseUp(juce::MouseEvent const& e) {
	if (std::exchange(dragging_, false)) {
		window_.act([&] { window_.model.end(knob); });
		if (map_) {
			window_.showModelPassing(false);
		}
		repaint();
		return;
	}
	if (stale_ || e.mods.isPopupMenu() || e.mouseWasDraggedSinceMouseDown() || shown_.idle || shown_.name.empty() || e.getNumberOfClicks() > 1) {
		return;
	}
	if (map_) {
		window_.overlay().open(Overlay::Kind::Map, false);
	}
	else if (int const cell = cellAt(e.position); cell >= 0) {
		moveTo(placeOfCell(cell, shown_.choices));
	}
}

void Control::mouseDoubleClick(juce::MouseEvent const& e) {
	if (!e.mods.isPopupMenu() && !map_) {
		window_.act([&] { window_.model.letGo(knob); });
		window_.turned();
	}
}

void Control::mouseWheelMove(juce::MouseEvent const& e, juce::MouseWheelDetails const& wheel) {
	if (e.mods.isAnyMouseButtonDown() || wheel.isInertial) {
		return;
	}
	float const up = wheel.isReversed ? -wheel.deltaY : wheel.deltaY;
	if (!wheel.isSmooth) {
		wheel_ = up > 0 ? 1.0f : up < 0 ? -1.0f : 0.0f;
	}
	else {
		wheel_ += up * 20; // a finger's width on a trackpad is some notches
	}
	if (int const notches = int(wheel_); notches != 0) {
		wheel_ -= float(notches);
		move(float(notches) * (e.mods.isShiftDown() && shown_.choices == 0 && !map_ ? .1f : 1.0f));
	}
}

void Control::showMenu() {
	juce::PopupMenu menu;
	juce::Component::SafePointer<Control> const safe(this);
	menu.addItem(utf8("Back to the preset's value (" + shown_.presetText + ")"), shown_.set, false, [safe] {
		if (safe != nullptr) {
			safe->window_.act([&] { safe->window_.model.letGo(safe->knob); });
		}
	});
	if (window_.parameter) {
		window_.addHostMenu(window_.parameter(knob), menu);
	}
	menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(*this).withMousePosition());
}

std::unique_ptr<juce::AccessibilityHandler> Control::createAccessibilityHandler() {
	return std::make_unique<Handler>(*this, juce::AccessibilityRole::slider, juce::AccessibilityActions(),
	                                 juce::AccessibilityHandler::Interfaces{std::make_unique<ControlValue>(*this)});
}

// ---- what lies open

Overlay::Overlay(Window& window) : window_(window) {
	setBounds(0, 0, int(kWidth), int(kHeight));
	setMouseClickGrabsKeyboardFocus(false);
	setVisible(false);
}

void Overlay::open(Kind kind, bool byKeys) {
	window_.settle();
	kind_ = kind;
	byKeys_ = byKeys;
	sound_ = window_.model.changes();
	rows_.clear();
	own_ = false;
	now_ = hot_ = -1;
	auto const& model = window_.model;
	if (kind == Kind::Presets) {
		auto const [first, count] = presetsOf(window_.synth());
		own_ = model.setsOwnIsAside();
		if (own_) {
			rows_.add("The set's own sound");
		}
		for (int i = 0; i < count; i++) {
			rows_.add(utf8(presets()[size_t(first + i)].name));
		}
		now_ = model.preset() < 0 ? -1 : model.preset() - first + own_;
	}
	else if (kind == Kind::Sizes) {
		for (int const size : kSizes) {
			rows_.add(juce::String(size) + kPercent);
		}
		now_ = rows_.indexOf(juce::String(window_.size()) + kPercent);
	}
	else if (kind == Kind::Map) {
		map_ = model.asked().map();
		cells_ = cellsOf(map_);
		for (auto const& place : map_) {
			rows_.add(utf8(place.name));
		}
		now_ = window_.control(0).isMap() ? model.mapPlace() : -1;
	}
	else if (kind == Kind::About) {
		rows_ = {"Sources and licenses", "Manual", "Close"};
	}
	if (byKeys) {
		hot_ = kind == Kind::About ? 2 : std::max(now_, 0);
	}
	setVisible(true);
	toFront(false);
	window_.refresh();
	window_.repaint();
	if (auto* const handler = getAccessibilityHandler(); handler != nullptr && byKeys) {
		handler->notifyAccessibilityEvent(juce::AccessibilityEvent::structureChanged);
	}
}

void Overlay::close() {
	kind_ = Kind::None;
	setVisible(false);
	window_.refresh();
	window_.repaint();
}

int Overlay::perColumn() const {
	return kind_ == Kind::Presets ? 11 : rows_.size();
}
juce::Rectangle<float> Overlay::box() const {
	if (kind_ == Kind::About) {
		return {130, 64, 460, 252};
	}
	if (kind_ == Kind::Map) {
		return {0, 54, kWidth, 256};
	}
	float const right = 710, tall = float(std::min(perColumn(), rows_.size())) * kRow + 2 * kMargin;
	if (kind_ == Kind::Sizes) {
		return {right - 92, 329 - tall, 92, tall};
	}
	float const wide = std::ceil(float(rows_.size()) / float(perColumn())) * 153 + 2 * kMargin;
	return {right - wide, 44, wide, tall};
}
juce::Rectangle<float> Overlay::rowBounds(int row) const {
	switch (kind_) {
	case Kind::Map:
		return row >= 0 && row < int(cells_.size()) ? mapCell(cells_[size_t(row)]) : juce::Rectangle<float>();
	case Kind::About:
		return row == 0 ? juce::Rectangle<float>(150, 268, 146, 28) : row == 1 ? juce::Rectangle<float>(304, 268, 70, 28) : juce::Rectangle<float>(500, 268, 70, 28);
	default: {
		auto const all = box();
		float const wide = kind_ == Kind::Sizes ? all.getWidth() - 2 * kMargin : 151.0f;
		return {all.getX() + kMargin + float(row / perColumn()) * 153, all.getY() + kMargin + float(row % perColumn()) * kRow, wide, kRow - 1};
	}
	}
}
int Overlay::rowAt(juce::Point<float> at) const {
	for (int i = 0; i < rows_.size(); i++) {
		if (rowBounds(i).expanded(0, .5f).contains(at)) {
			return i;
		}
	}
	return -1;
}

void Overlay::setHot(int row) {
	if (std::exchange(hot_, row) != row) {
		repaint();
		window_.refresh();
		if (byKeys_ && row >= 0 && kind_ != Kind::About) {
			juce::AccessibilityHandler::postAnnouncement(rows_[row], juce::AccessibilityHandler::AnnouncementPriority::medium);
		}
	}
}

juce::String Overlay::help() const {
	auto const& model = window_.model;
	if (hot_ < 0 || hot_ >= rows_.size()) {
		switch (kind_) {
		case Kind::Presets:
			return "All presets of " + juce::String(synthName(std::max(window_.synth(), 0))) + ".";
		case Kind::Sizes:
			return "The window's size.";
		case Kind::Map: {
			auto const now = model.mapPlace();
			return now < int(map_.size()) ? utf8(helpOfPlace(map_[size_t(now)])) : juce::String();
		}
		default:
			return {};
		}
	}
	switch (kind_) {
	case Kind::Presets:
		if (own_ && hot_ == 0) {
			return juce::String(byKeys_ ? "Return brings" : "Click for") + " the set's own sound. This version can't play it, but saves it with the set.";
		}
		return byKeys_ ? "Return loads " + rows_[hot_] + ". Escape closes the list." : "Click to load " + rows_[hot_] + ".";
	case Kind::Sizes:
		if (!window_.fits(kSizes[hot_])) {
			return rows_[hot_] + " doesn't fit this screen.";
		}
		return byKeys_ ? "Return makes the window " + rows_[hot_] + ". Escape closes the list." : "Click makes the window " + rows_[hot_] + ".";
	case Kind::Map:
		return utf8(helpOfPlace(map_[size_t(hot_)]));
	default:
		return {};
	}
}

void Overlay::choose(int row) {
	if (row < 0 || row >= rows_.size()) {
		return;
	}
	auto& model = window_.model;
	if (hasTheWords() && kind_ != Kind::Sizes && sound_ != model.changes()) { // the host has loaded another one under it
		close();
		return;
	}
	switch (kind_) {
	case Kind::Presets: {
		int const preset = presetsOf(window_.synth()).first + row - own_;
		bool const own = own_ && row == 0;
		close();
		window_.act([&] { own ? model.bringSetsOwn() : model.choosePreset(preset); });
		break;
	}
	case Kind::Sizes:
		if (window_.fits(kSizes[row])) {
			close();
			window_.setSize(kSizes[row]);
			window_.refresh();
		}
		break;
	case Kind::Map:
		close();
		window_.act([&] { model.chooseModel(row); });
		break;
	case Kind::About:
		if (row == 2) {
			close();
		}
		else {
			window_.openLink(juce::URL(row == 0 ? "https://github.com/ericdahl-dev/DeluQ-Plugins/blob/main/NOTICE.md" : "https://ericdahl-dev.github.io/DeluQ/manual/"));
		}
		break;
	case Kind::None:
		break;
	}
}

bool Overlay::key(juce::KeyPress const& key) {
	int const code = key.getKeyCode(), last = rows_.size() - 1, column = perColumn();
	if (code == juce::KeyPress::escapeKey) {
		close();
		return true;
	}
	if (code == juce::KeyPress::returnKey || code == juce::KeyPress::spaceKey) {
		choose(hot_);
		return true;
	}
	if (code == juce::KeyPress::deleteKey || code == juce::KeyPress::backspaceKey) {
		return true;
	}
	int const step = code == juce::KeyPress::upKey || code == juce::KeyPress::leftKey      ? -1
	                 : code == juce::KeyPress::downKey || code == juce::KeyPress::rightKey ? 1
	                                                                                        : 0;
	bool const sideways = code == juce::KeyPress::leftKey || code == juce::KeyPress::rightKey;
	bool const isPage = code == juce::KeyPress::pageUpKey || code == juce::KeyPress::pageDownKey;
	if (kind_ == Kind::Map && (sideways || isPage)) { // the next column, in the same row if it has one
		int const way = code == juce::KeyPress::leftKey || code == juce::KeyPress::pageUpKey ? -1 : 1;
		auto const from = cells_[size_t(hot_)];
		int to = -1;
		for (int i = 0; i <= last; i++) {
			if (cells_[size_t(i)].column == from.column + way && cells_[size_t(i)].row <= from.row) {
				to = i;
			}
		}
		setHot(to < 0 ? hot_ : to);
		return true;
	}
	if (step != 0) {
		int const by = sideways && kind_ == Kind::Presets ? step * column : step;
		setHot(hot_ + by >= 0 && hot_ + by <= last ? hot_ + by : hot_);
		return true;
	}
	if (isPage) {
		setHot(std::clamp(hot_ + (code == juce::KeyPress::pageUpKey ? -column : column), 0, last));
		return true;
	}
	if (code == juce::KeyPress::homeKey || code == juce::KeyPress::endKey) {
		setHot(code == juce::KeyPress::homeKey ? 0 : last);
		return true;
	}
	auto const letter = juce::CharacterFunctions::toUpperCase(key.getTextCharacter());
	if (juce::CharacterFunctions::isLetterOrDigit(letter)) { // the next name with it: after a preset's number, "M17", too
		for (int i = 1; i <= rows_.size(); i++) {
			int const row = (hot_ + i) % rows_.size();
			auto const name = kind_ == Kind::Presets && !(own_ && row == 0) ? rows_[row].fromFirstOccurrenceOf(" ", false, false) : rows_[row];
			if (name.isNotEmpty() && juce::CharacterFunctions::toUpperCase(name[0]) == letter) {
				setHot(row);
				break;
			}
		}
		return true;
	}
	return false;
}

void Overlay::mouseMove(juce::MouseEvent const& e) {
	if (!byKeys_ || kind_ == Kind::About) {
		setHot(rowAt(e.position));
	}
}
void Overlay::mouseExit(juce::MouseEvent const&) {
	if (!byKeys_) {
		setHot(-1);
	}
}
void Overlay::mouseUp(juce::MouseEvent const& e) {
	window_.focus(nullptr);
	if (int const row = rowAt(e.position); row >= 0) {
		choose(row);
	}
	else if (!box().contains(e.position)) {
		close();
	}
}

void Overlay::paint(juce::Graphics& g) {
	Pen pen(g, {});
	if (kind_ == Kind::Map) {
		drawMap(pen, map_, window_.model.mapPlace(), hot_);
	}
	else if (kind_ == Kind::About) {
		drawAbout(pen);
	}
	else if (kind_ != Kind::None) {
		drawList(pen);
	}
}

void Overlay::drawList(Pen& pen) {
	auto const all = box();
	float const below = 3;
	pen.box(all.getX() + 2, all.getY() + below, all.getWidth(), all.getHeight(), juce::Colours::black, 4, {}, .35f);
	pen.box(all.getX(), all.getY(), all.getWidth(), all.getHeight(), kFrame.menu, 4, {kFrame.line, 1});
	for (int row = 0; row < rows_.size(); row++) {
		auto const at = rowBounds(row);
		float const x = at.getX(), y = at.getY();
		bool const hot = row == hot_;
		if (hot) {
			pen.box(x, y, at.getWidth(), at.getHeight(), kFrame.ink, 2);
		}
		bool const tooLarge = kind_ == Kind::Sizes && !window_.fits(kSizes[row]);
		Colour const ink = hot ? kFrame.back : tooLarge ? kFrame.off : kFrame.ink;
		if (row == now_) {
			juce::Path check;
			check.startNewSubPath(x + 6, y + 11);
			check.lineTo(x + 10, y + 15.5f);
			check.lineTo(x + 17, y + 6.5f);
			pen.shape(check, {}, {ink, 2});
		}
		if (own_ && row == 0) { // an arrow that comes back, and a line under the row
			pen.line(x + 4, y + 22.5f, x + 147, y + 22.5f, kFrame.line, 1);
			juce::Path back;
			back.startNewSubPath(x + 9.5f, y + 5);
			back.lineTo(x + 5, y + 9);
			back.lineTo(x + 9.5f, y + 13);
			back.startNewSubPath(x + 5, y + 9);
			back.lineTo(x + 13, y + 9);
			back.quadraticTo(x + 17, y + 9, x + 17, y + 12.5f);
			back.quadraticTo(x + 17, y + 16, x + 13, y + 16);
			back.lineTo(x + 10, y + 16);
			pen.shape(back, {}, {ink, 1.6f});
		}
		pen.text(x + 22, y + 16, rows_[row], row == now_ ? Type::Bold : Type::Medium, 14, ink, At::Left, kind_ == Kind::Sizes ? 56.0f : 127.0f,
		         hot ? kFrame.ink : kFrame.menu);
	}
}

void Overlay::drawAbout(Pen& pen) {
	pen.box(0, kRail, kWidth, kStrip - kRail, juce::Colours::black, 0, {}, .55f);
	auto const all = box();
	pen.box(all.getX(), all.getY(), all.getWidth(), all.getHeight(), kFrame.menu, 4, {kFrame.line, 1});
	pen.text(150, 96, "DeluQ", Type::Bold, 22, kFrame.ink, At::Left, 420, kFrame.menu);
	pen.text(150, 118, "Version " DELUQ_VERSION, Type::Medium, 14, kFrame.dim, At::Left, 420, kFrame.menu);
	float y = 143;
	for (char const* const line : {"Copyright 2026 Eric Dahl and others, named under Sources and licenses.",
	                               "Free software: you may share and change it under the GNU GPL, version 3.", "It comes without any warranty.",
	                               "RXL plays drum voices modified for DeluQ in December 2026.",
	                               "Not connected with the makers of any other instrument or plugin."}) {
		pen.text(150, y, line, Type::SemiBold, 14, kFrame.ink, At::Left, 420, kFrame.menu);
		y += 23;
	}
	for (int i = 0; i < 3; i++) {
		auto const at = rowBounds(i);
		bool const light = i == 2;
		Colour const fill = light ? kFrame.ink : i == hot_ && !byKeys_ ? kFrame.lighter : kFrame.raised;
		pen.box(at.getX(), at.getY(), at.getWidth(), at.getHeight(), fill, 3);
		pen.text(at.getCentreX(), 287, rows_[i], Type::SemiBold, 14, light ? kFrame.back : kFrame.ink, At::Middle, at.getWidth() - 8, fill);
		if (byKeys_ && i == hot_) {
			pen.box(at.getX() + 1.5f, at.getY() + 1.5f, at.getWidth() - 3, at.getHeight() - 3, {}, 3, {light ? kFrame.back : kFrame.ink, 2});
		}
	}
}

std::unique_ptr<juce::AccessibilityHandler> Overlay::createAccessibilityHandler() {
	class Open final : public juce::AccessibilityHandler {
	public:
		explicit Open(Overlay& overlay) : AccessibilityHandler(overlay, juce::AccessibilityRole::list), overlay_(overlay) {}
		juce::String getTitle() const override {
			switch (overlay_.kind()) {
			case Kind::Presets:
				return "Presets";
			case Kind::Sizes:
				return "Window sizes";
			case Kind::Map:
				return "Models";
			default:
				return "About DeluQ";
			}
		}
		juce::String getDescription() const override {
			int const hot = overlay_.hot();
			return hot >= 0 && hot < overlay_.rows().size() ? overlay_.rows()[hot] : juce::String();
		}

	private:
		Overlay& overlay_;
	};
	return std::make_unique<Open>(*this);
}

// ---- the window

Window::Window(Model& its) : model(its) {
	setWantsKeyboardFocus(true);
	setMouseClickGrabsKeyboardFocus(false);
	Component::setSize(int(kWidth), int(kHeight));
	auto const add = [&](FrameKind kind, int synth = -1) {
		buttons_.push_back(std::make_unique<FrameButton>(*this, kind, synth));
		addAndMakeVisible(*buttons_.back());
	};
	for (int i = 0; i < kSynths; i++) {
		add(FrameKind::Tab, i);
	}
	for (auto const kind : {FrameKind::Previous, FrameKind::Next, FrameKind::Preset, FrameKind::Load}) {
		add(kind);
	}
	for (int i = 0; i < kKnobs; i++) {
		controls_[size_t(i)] = std::make_unique<Control>(*this, i);
		addAndMakeVisible(*controls_[size_t(i)]);
	}
	for (auto const kind : {FrameKind::PutBack, FrameKind::Cross, FrameKind::Size, FrameKind::About}) {
		add(kind);
	}
	addChildComponent(overlay_);
	int order = 1;
	for (auto const& button : buttons_) {
		button->setExplicitFocusOrder(button->kind <= FrameKind::Load ? order++ : 100 + order++);
	}
	for (auto const& control : controls_) {
		control->setExplicitFocusOrder(50 + control->knob);
	}
	event_ = model.event().number; // what happened before the window was open isn't news
	refresh();
	startTimerHz(30);
}
Window::~Window() {
	stopTimer();
	settle();
	for (auto const& control : controls_) { // closed in the middle of a drag: the host still has to hear its end
		if (control->isDragged()) {
			model.end(control->knob);
		}
	}
}

FrameButton& Window::button(FrameKind kind, int synth) {
	return **std::ranges::find_if(buttons_, [&](auto const& button) { return button->kind == kind && button->synth == synth; });
}

void Window::timerCallback() {
	if (modelMoves_ && clockMs() - modelMovedAt_ >= kModelRests) {
		settle();
	}
	refresh();
}

void Window::settle() {
	if (std::exchange(modelMoves_, false)) {
		model.end(0);
		refresh();
	}
}
void Window::act(std::function<void()> const& what) {
	settle();
	what();
	refresh();
}
void Window::moveModel(int place) {
	if (synth_ < 0 || map_.empty()) {
		return;
	}
	if (!modelMoves_) {
		model.begin(0);
		modelMoves_ = true;
	}
	model.turn(0, model.asked().mapValue(place));
	modelMovedAt_ = clockMs();
	turned();
	refresh();
}
void Window::showModelPassing(bool passing) {
	if (passing) {
		overlay_.open(Overlay::Kind::Map, false);
	}
	else {
		overlay_.close();
	}
}

Headings Window::headings() const {
	Headings says;
	if (synth_ == 5) {
		int const now = model.mapPlace();
		says.model = now < int(map_.size()) ? map_[size_t(now)].name : "";
		says.isDrum = controls_[5]->shown().name.empty();
		says.hasSecond = !controls_[7]->shown().name.empty();
	}
	else if (synth_ == 4) {
		says.type = model.asked().settingText(0, 1);
		says.sideBySide = model.asked().setting(0, 5) != 0 && says.type == "TONE";
	}
	return says;
}

void Window::refresh() {
	int const synth = model.synth(), changes = model.changes();
	bool repaintAll = false;
	if (synth != synth_ || changes != changes_) {
		repaintAll = synth != synth_;
		synth_ = synth;
		changes_ = changes;
		map_ = model.asked().map();
		cells_ = cellsOf(map_);
		if (overlay_.kind() == Overlay::Kind::Presets || overlay_.kind() == Overlay::Kind::Map) {
			overlay_.close(); // it is about the sound before
		}
		for (auto const& control : controls_) {
			control->letSoundGo();
		}
		for (auto const& button : buttons_) {
			button->repaint();
		}
	}
	for (auto const& control : controls_) {
		auto shown = synth_ < 0 ? Shown() : model.knob(control->knob);
		std::optional<MapShown> map;
		if (control->knob == 0 && !map_.empty()) {
			map = MapShown{cells_, model.mapPlace(), model.asked().mapPlace(shown.preset), {}};
			map->group = map->now < int(map_.size()) ? map_[size_t(map->now)].group : "";
		}
		control->show(std::move(shown), std::move(map));
	}
	if (auto now = headings(); repaintAll || !(now == headings_)) {
		headings_ = std::move(now);
		panel_ = {};
		repaintAll = true;
	}
	if (repaintAll) {
		panel_ = {};
		repaint();
	}

	auto const event = model.event();
	if (event.number != event_) {
		event_ = event.number;
		fresh_ = event.kind != Event::Kind::None && event.kind != Event::Kind::Refused;
		freshHover_ = hovered_;
		freshFocus_ = focused_;
		if (auto const words = utf8(wordsOf(event)); words.isNotEmpty()) {
			announced_ = words;
			juce::AccessibilityHandler::postAnnouncement(words, juce::AccessibilityHandler::AnnouncementPriority::medium);
		}
	}
	place();
	if (overlay_.kind() == Overlay::Kind::Map) { // the host may move MODEL while it is open
		overlay_.repaint();
	}
	if (auto now = says(); !(now == said_) || hasPutBack() != hadPutBack_) {
		said_ = std::move(now);
		hadPutBack_ = hasPutBack();
		repaint(0, int(kStrip), int(kWidth), int(kHeight - kStrip));
	}
}

/// Which parts there are now.
void Window::place() {
	bool const plays = synth_ >= 0, refusing = isRefusing(), offers = hasPutBack();
	for (auto const& button : buttons_) {
		switch (button->kind) {
		case FrameKind::Previous:
		case FrameKind::Next:
		case FrameKind::Preset:
			button->setEnabled(plays);
			break;
		case FrameKind::PutBack:
			button->setVisible(offers);
			break;
		case FrameKind::Cross:
			button->setVisible(refusing);
			break;
		case FrameKind::Size:
		case FrameKind::About:
			button->setVisible(!refusing);
			break;
		default:
			break;
		}
	}
	for (auto const& control : controls_) {
		control->setVisible(plays);
	}
	for (Part** const part : {&hovered_, &focused_}) {
		if (*part != nullptr && (!(*part)->isVisible() || !(*part)->isEnabled())) {
			*part = nullptr;
		}
	}
}

bool Window::isRefusing() const {
	return model.event().kind == Event::Kind::Refused && held_.isEmpty() && !overlay_.hasTheWords();
}
bool Window::hasPutBack() const {
	return model.offer().has_value() && held_.isEmpty() && !overlay_.hasTheWords() && !isRefusing();
}
bool Window::isFresh() const {
	return fresh_ && (hovered_ == nullptr || hovered_ == freshHover_) && (focused_ == nullptr || focused_ == freshFocus_);
}

juce::String Window::fitting(std::function<std::string(Room)> const& words, float width) const {
	auto const its = font(Type::SemiBold, 13.5f);
	for (Room room;; room.two--, room.one--) {
		auto const text = utf8(words(room));
		if (room.two <= 9 || widthOf(text, its) <= width) {
			return text;
		}
	}
}

Window::Said Window::says() const {
	using Look = Said::Look;
	if (!held_.isEmpty()) {
		return {Look::Plain, held_.size() > 1 ? juce::String("Only one file at a time.")
		                                      : utf8("Let go to load " + cutFile(juce::File(held_[0]).getFileName().toStdString(), 24) + ".")};
	}
	if (overlay_.hasTheWords()) {
		return {Look::Plain, overlay_.help()};
	}
	auto const event = model.event();
	if (event.kind == Event::Kind::Refused) {
		return {Look::Warning, fitting([&](Room room) { return wordsOf(event, room); }, 648)};
	}
	auto const offer = model.offer();
	float const width = offer ? 530 : 612;
	if (event.kind != Event::Kind::None && isFresh()) {
		return {Look::Plain, fitting([&](Room room) { return wordsOf(event, room); }, width)};
	}
	for (Part const* const part : {hovered_, focused_}) {
		if (part != nullptr) {
			auto const* const button = dynamic_cast<FrameButton const*>(part);
			auto const words = button != nullptr && button->kind == FrameKind::PutBack && offer
			                       ? fitting([&](Room room) { return wordsOf(*offer, room); }, width)
			                       : part->help({.keys = part == focused_ && part != hovered_, .narrow = offer.has_value()});
			if (words.isNotEmpty()) {
				return {Look::Plain, words};
			}
		}
	}
	if (offer) {
		return {Look::Quiet, fitting([&](Room room) { return wordsOf(*offer, room); }, width)};
	}
	if (synth_ == 5 && controls_[0]->isMap()) {
		if (int const now = model.mapPlace(); now < int(map_.size())) {
			return {Look::Quiet, utf8(sentence(map_[size_t(now)].line) + ".")};
		}
	}
	return {Look::Quiet, synth_ == 4 ? "RXL plays modified drum voices. See the manual." : "Drop a DeluQ preset on this window to load it."};
}

juce::String Window::presetName() const {
	return utf8(model.name());
}
juce::String Window::presetCount() const {
	if (synth_ < 0) {
		return {};
	}
	if (int const preset = model.preset(); preset >= 0) {
		auto const [first, count] = presetsOf(synth_);
		return juce::String(preset - first + 1) + " of " + juce::String(count);
	}
	return model.isFile() ? "file" : "";
}

// ---- pointer and keyboard

void Window::hover(Part* part) {
	hovered_ = part->isEnabled() ? part : nullptr;
	if (fresh_ && hovered_ != nullptr && hovered_ != freshHover_) {
		fresh_ = false;
	}
	part->repaint();
	refresh();
}
void Window::unhover(Part* part) {
	if (hovered_ == part) {
		hovered_ = nullptr;
	}
	part->repaint();
	refresh();
}
void Window::turned() {
	fresh_ = false;
}

void Window::focusCame(Part* part) {
	auto* const before = std::exchange(focused_, part);
	if (before != part) {
		settle();
		if (fresh_ && part != nullptr && part != freshFocus_) {
			fresh_ = false;
		}
		for (Part* const one : {before, part}) {
			if (one != nullptr) {
				one->repaint();
			}
		}
		refresh();
	}
}
void Window::focusWent(Part* part) {
	if (focused_ == part) {
		focusCame(nullptr);
	}
}
void Window::focus(Part* part) {
	if (part != nullptr && isShowing()) {
		part->grabKeyboardFocus();
	}
	else if (focused_ != nullptr && isShowing()) {
		grabKeyboardFocus(); // the window itself, which passes every key but Tab on
	}
	focusCame(part); // also where there is no screen
}
void Window::focusGained(FocusChangeType) {
	focusCame(nullptr);
}
void Window::mouseDown(juce::MouseEvent const&) {
	focus(nullptr);
}

std::vector<Part*> Window::stops() {
	std::vector<Part*> all;
	auto* const focusedTab = dynamic_cast<FrameButton*>(focused_);
	int const tab = focusedTab != nullptr && focusedTab->kind == FrameKind::Tab ? focusedTab->synth : std::max(synth_, 0);
	auto const addButtons = [&](auto const& kinds) {
		for (auto const kind : kinds) {
			if (auto& one = button(kind); one.isVisible() && one.isEnabled()) {
				all.push_back(&one);
			}
		}
	};
	all.push_back(&button(FrameKind::Tab, tab));
	addButtons(std::array{FrameKind::Previous, FrameKind::Next, FrameKind::Preset, FrameKind::Load});
	for (auto const& control : controls_) {
		if (control->isVisible() && control->isEnabled()) {
			all.push_back(control.get());
		}
	}
	addButtons(std::array{FrameKind::PutBack, FrameKind::Cross, FrameKind::Size, FrameKind::About});
	return all;
}

bool Window::keyPressed(juce::KeyPress const& key) {
	int const code = key.getKeyCode();
	auto const mods = key.getModifiers();
	if (mods.isCommandDown() || mods.isCtrlDown() || mods.isAltDown()) {
		return false;
	}
	if (code == juce::KeyPress::tabKey) {
		if (overlay_.kind() != Overlay::Kind::None) {
			overlay_.close();
		}
		auto const all = stops();
		auto const at = std::ranges::find(all, focused_);
		int const count = int(all.size()), now = at == all.end() ? (mods.isShiftDown() ? count : -1) : int(at - all.begin());
		focus(all[size_t((now + (mods.isShiftDown() ? -1 : 1) + count) % count)]);
		return true;
	}
	if (overlay_.kind() != Overlay::Kind::None) {
		return overlay_.isByKeys() && overlay_.key(key);
	}
	if (focused_ == nullptr) {
		return false;
	}
	if (code == juce::KeyPress::escapeKey) {
		if (isRefusing()) {
			act([&] { model.closeRefusal(); });
		}
		else {
			focus(nullptr);
		}
		return true;
	}
	bool const left = code == juce::KeyPress::leftKey, right = code == juce::KeyPress::rightKey;
	if (auto* const control = dynamic_cast<Control*>(focused_)) {
		if (left || right) {
			for (int i = control->knob + (right ? 1 : -1); i >= 0 && i < kKnobs; i += right ? 1 : -1) {
				if (controls_[size_t(i)]->isEnabled()) {
					focus(controls_[size_t(i)].get());
					break;
				}
			}
			return true;
		}
		float const step = control->isMap() || control->shown().choices > 0 ? 1.0f : mods.isShiftDown() ? .1f : 1.0f;
		bool const up = code == juce::KeyPress::upKey || code == juce::KeyPress::pageUpKey;
		if (code == juce::KeyPress::upKey || code == juce::KeyPress::downKey) {
			control->move(up ? step : -step);
			return true;
		}
		if (code == juce::KeyPress::pageUpKey || code == juce::KeyPress::pageDownKey) {
			if (control->isMap()) { // the first model of the next group, or of the last one
				int const now = model.mapPlace(), column = cells_[size_t(now)].column + (up ? 1 : -1);
				auto const to = std::ranges::find(cells_, column, &MapShown::Cell::column);
				if (to != cells_.end()) {
					moveModel(int(to - cells_.begin()));
				}
			}
			else {
				control->move(control->shown().choices > 0 ? (up ? 1.0f : -1.0f) : (up ? 10.0f : -10.0f));
			}
			return true;
		}
		if (code == juce::KeyPress::homeKey || code == juce::KeyPress::endKey) {
			bool const end = code == juce::KeyPress::endKey;
			if (control->isMap()) {
				moveModel(end ? int(cells_.size()) - 1 : 0);
			}
			else {
				control->moveTo(end ? 1.0f : 0.0f);
			}
			return true;
		}
		if (code == juce::KeyPress::deleteKey || code == juce::KeyPress::backspaceKey) {
			act([&] { model.letGo(control->knob); });
			turned();
			refresh();
			return true;
		}
		if (code == juce::KeyPress::returnKey && control->isMap()) {
			overlay_.open(Overlay::Kind::Map, true);
			return true;
		}
		return false;
	}
	auto* const button = dynamic_cast<FrameButton*>(focused_);
	if (code == juce::KeyPress::returnKey || code == juce::KeyPress::spaceKey) {
		button->press();
		return true;
	}
	if ((left || right) && button->kind == FrameKind::Tab) {
		focus(&this->button(FrameKind::Tab, std::clamp(button->synth + (right ? 1 : -1), 0, kSynths - 1)));
		return true;
	}
	return false;
}

// ---- files

void Window::chooseFile() {
	settle();
	chooser_ = std::make_unique<juce::FileChooser>("Load a DeluQ preset", lastFolder(), "*.xml;*.XML");
	juce::Component::SafePointer<Window> const safe(this);
	chooser_->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [safe](juce::FileChooser const& chooser) {
		if (auto const file = chooser.getResult(); safe != nullptr && file != juce::File()) {
			keepFolder(file);
			safe->act([&] { (void)safe->model.loadFile(file); });
		}
	});
}

bool Window::isInterestedInFileDrag(juce::StringArray const& files) {
	return std::ranges::any_of(files, isPreset);
}
void Window::fileDragEnter(juce::StringArray const& files, int, int) {
	held_ = files;
	refresh();
	repaint();
}
void Window::fileDragExit(juce::StringArray const&) {
	held_.clear();
	refresh();
	repaint();
}
void Window::filesDropped(juce::StringArray const& files, int, int) {
	held_.clear();
	if (overlay_.kind() != Overlay::Kind::None) {
		overlay_.close();
	}
	act([&] { (void)model.dropFiles(files); });
	repaint();
}

// ---- drawing

void Window::paint(juce::Graphics& g) {
	Pen pen(g, {});
	pen.box(0, 0, kWidth, kRail, kFrame.back);
	pen.text(12, 32, "DeluQ", Type::Bold, 21, kFrame.ink, At::Left, 54, kFrame.back);
	if (synth_ < 0) {
		pen.box(0, kRail, kWidth, kStrip - kRail, kFrame.raised);
		pen.text(kWidth / 2, 160, "This set's sound is for a synth that this version of DeluQ doesn't have.", Type::SemiBold, 17, kFrame.ink, At::Middle, 680, kFrame.raised);
		pen.text(kWidth / 2, 188, "It is kept as it is, and saved with the set. Nothing plays.", Type::SemiBold, 15, kFrame.ink, At::Middle, 680, kFrame.raised);
		pen.text(kWidth / 2, 212, "Choose a synth or load a file to play something else.", Type::SemiBold, 15, kFrame.ink, At::Middle, 680, kFrame.raised);
	}
	else if (g.getClipBounds().toFloat().intersects(juce::Rectangle<float>(0, kRail, kWidth, kStrip - kRail))) {
		// Once at the size it is seen in, not for each move of a knob
		float const scale = std::clamp(g.getInternalContext().getPhysicalPixelScaleFactor(), 1.0f, 8.0f);
		if (!panel_.isValid() || !juce::approximatelyEqual(scale, panelScale_)) {
			panelScale_ = scale;
			panel_ = juce::Image(juce::Image::RGB, juce::roundToInt(kWidth * scale), juce::roundToInt((kStrip - kRail) * scale), true);
			juce::Graphics inside(panel_);
			inside.addTransform(juce::AffineTransform::scale(scale));
			Pen panel(inside, {0, kRail});
			drawPanel(panel, synth_, headings_);
		}
		g.drawImageTransformed(panel_, juce::AffineTransform::scale(1 / scale).translated(0, kRail));
	}

	bool const warns = said_.look == Said::Look::Warning;
	Colour const on = warns ? kFrame.warning : kFrame.back;
	pen.box(0, kStrip, kWidth, kHeight - kStrip, on);
	if (warns) {
		juce::Path sign;
		sign.addTriangle(20, 337.5f, 28.5f, 353, 11.5f, 353);
		pen.shape(sign, kFrame.warningInk);
		pen.line(20, 343, 20, 348, kFrame.warning, 2);
		pen.disc(20, 350.6f, 1.1f, kFrame.warning);
	}
	bool const quiet = said_.look == Said::Look::Quiet;
	pen.text(warns ? 36.0f : 12.0f, 350.5f, said_.text, quiet ? Type::Medium : Type::SemiBold, 13.5f, warns ? kFrame.warningInk : quiet ? kFrame.dim : kFrame.ink,
	         At::Left, warns ? 648.0f : hasPutBack() ? 530.0f : 612.0f, on);
}

void Window::paintOverChildren(juce::Graphics& g) {
	if (!held_.isEmpty()) {
		Pen pen(g, {});
		pen.box(6, 54, kWidth - 12, 272, {}, 4, {synth_ < 0 ? kFrame.ink : lookOf(synth_).ink, 3});
	}
}

std::unique_ptr<juce::AccessibilityHandler> Window::createAccessibilityHandler() {
	class Whole final : public juce::AccessibilityHandler {
	public:
		explicit Whole(Window& window) : AccessibilityHandler(window, juce::AccessibilityRole::group), window_(window) {}
		juce::String getTitle() const override { return "DeluQ"; }
		juce::String getDescription() const override { return window_.says().text; }

	private:
		Window& window_;
	};
	return std::make_unique<Whole>(*this);
}

} // namespace deluq
