// DeluQ's window in the units of its design, 720 x 360: the frame (synths, preset, file, the strip of words), the row of eight controls, and
// what opens over them. A face draws the controls (DeluqFace), the model knows and does everything else (DeluqModel).
#pragma once
#include "DeluqFace.h"
#include "DeluqHelp.h"
#include "DeluqModel.h"
#include <functional>
#include <juce_gui_extra/juce_gui_extra.h>
#include <memory>

namespace deluq {

class Window;

/// Anything that the pointer or the keyboard can be on.
class Part : public juce::Component {
public:
	explicit Part(Window& window);
	void mouseEnter(juce::MouseEvent const&) override;
	void mouseExit(juce::MouseEvent const&) override;
	void focusGained(FocusChangeType) override;
	void focusLost(FocusChangeType) override;
	void paint(juce::Graphics& g) final;

	virtual void draw(Pen& pen) = 0;
	virtual void press() {}
	/// The strip's words for it.
	[[nodiscard]] virtual juce::String help(HelpFor how) const = 0;
	/// The screen reader's.
	[[nodiscard]] virtual juce::String spoken() const = 0;
	[[nodiscard]] bool isHovered() const;
	[[nodiscard]] bool isFocused() const;

protected:
	Window& window_;
};

/// A button of the frame.
class FrameButton final : public Part {
public:
	enum class Kind { Tab, Previous, Next, Preset, Load, PutBack, Cross, Size, About };
	FrameButton(Window& window, Kind kind, int synth = -1);

	Kind const kind;
	int const synth; ///< a tab's

	void draw(Pen& pen) override;
	void press() override;
	[[nodiscard]] juce::String help(HelpFor how) const override;
	[[nodiscard]] juce::String spoken() const override;
	void mouseDown(juce::MouseEvent const& e) override;
	void mouseUp(juce::MouseEvent const& e) override;
	std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;

private:
	bool down_ = false;
};

/// One of the eight.
class Control final : public Part {
public:
	Control(Window& window, int knob);

	int const knob;

	/// What it shows now; paints again only if that has changed.
	void show(Shown shown, std::optional<MapShown> map);
	[[nodiscard]] Shown const& shown() const { return shown_; }
	[[nodiscard]] bool isMap() const { return map_.has_value(); }
	[[nodiscard]] bool isDragged() const { return dragging_; }

	void draw(Pen& pen) override;
	[[nodiscard]] juce::String help(HelpFor how) const override;
	[[nodiscard]] juce::String spoken() const override;
	[[nodiscard]] juce::String spokenState() const;
	/// Steps of a hundredth, or places of a stepped one or of the map.
	void move(float by);
	void moveTo(float place);

	/// The sound it was held for has gone: the gesture ends, and what the mouse still does until it is let go of is nothing.
	void letSoundGo();

	void mouseDown(juce::MouseEvent const& e) override;
	void mouseDrag(juce::MouseEvent const& e) override;
	void mouseUp(juce::MouseEvent const& e) override;
	void mouseDoubleClick(juce::MouseEvent const& e) override;
	void mouseWheelMove(juce::MouseEvent const& e, juce::MouseWheelDetails const& wheel) override;
	std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;

private:
	[[nodiscard]] int cellAt(juce::Point<float> at) const; ///< of a stepped one; -1: none
	void showMenu();
	void startDrag();

	Shown shown_;
	std::optional<MapShown> map_;
	bool dragging_ = false;
	bool stale_ = false; ///< the button went down on another sound
	float lastY_ = 0, value_ = 0;
	int cell_ = 0; ///< where a stepped one or the map was when the drag began
	float wheel_ = 0;
};

/// What lies open over the window: a list, the map or About. It takes every click, so that one outside closes it and does no more.
class Overlay final : public juce::Component {
public:
	enum class Kind { None, Presets, Sizes, Map, About };
	explicit Overlay(Window& window);

	void open(Kind kind, bool byKeys);
	void close();
	[[nodiscard]] Kind kind() const { return kind_; }
	/// A list or the map says what its rows are; About is all words itself.
	[[nodiscard]] bool hasTheWords() const { return kind_ != Kind::None && kind_ != Kind::About; }
	[[nodiscard]] bool isByKeys() const { return byKeys_; }
	[[nodiscard]] int hot() const { return hot_; }
	void setHot(int row);
	[[nodiscard]] juce::StringArray const& rows() const { return rows_; }
	[[nodiscard]] juce::Rectangle<float> rowBounds(int row) const;
	[[nodiscard]] juce::String help() const;
	/// Whether the key was one of an open list's.
	bool key(juce::KeyPress const& key);
	void choose(int row);

	void paint(juce::Graphics& g) override;
	void mouseMove(juce::MouseEvent const& e) override;
	void mouseExit(juce::MouseEvent const& e) override;
	void mouseUp(juce::MouseEvent const& e) override;
	std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;

private:
	[[nodiscard]] juce::Rectangle<float> box() const;
	[[nodiscard]] int rowAt(juce::Point<float> at) const;
	[[nodiscard]] int perColumn() const;
	void drawList(Pen& pen);
	void drawAbout(Pen& pen);

	Window& window_;
	Kind kind_ = Kind::None;
	bool byKeys_ = false, own_ = false;
	int hot_ = -1, now_ = -1;
	int sound_ = 0; ///< Model::changes() when it opened: the rows are that sound's
	juce::StringArray rows_;
	std::vector<MapShown::Cell> cells_;
	std::vector<Place> map_;
};

class Window final : public juce::Component, public juce::FileDragAndDropTarget, private juce::Timer {
public:
	explicit Window(Model& model);
	~Window() override;

	Model& model;
	/// The editor's: how large it is in percent, to make it another, and whether a size fits the screen.
	std::function<int()> size = [] { return 100; };
	std::function<void(int)> setSize = [](int) {};
	std::function<bool(int)> fits = [](int) { return true; };
	std::function<void(juce::AudioProcessorParameter&, juce::PopupMenu&)> addHostMenu = [](auto&, auto&) {};
	std::function<juce::AudioProcessorParameter&(int)> parameter;
	std::function<void(juce::URL)> openLink = [](juce::URL const& url) { url.launchInDefaultBrowser(); };

	// ---- what the parts tell it
	void hover(Part* part);
	void unhover(Part* part);
	void focus(Part* part); ///< nullptr: none
	void focusCame(Part* part);
	void focusWent(Part* part);
	/// A knob was turned here: what just happened gives way to help.
	void turned();
	/// M24's MODEL moved by the wheel or keys: it ends when it has rested, or with the next thing done.
	void moveModel(int place);
	void settle();
	void act(std::function<void()> const& what); ///< does it and shows what came of it
	void chooseFile();
	void showModelPassing(bool passing); ///< the map while MODEL is dragged

	// ---- what it shows
	struct Said {
		enum class Look { Quiet, Plain, Warning } look = Look::Quiet;
		juce::String text;
		bool operator==(Said const&) const = default;
	};
	[[nodiscard]] Said says() const;
	[[nodiscard]] bool hasPutBack() const;
	[[nodiscard]] bool isRefusing() const;
	[[nodiscard]] Part* hovered() const { return hovered_; }
	[[nodiscard]] Part* focused() const { return focused_; }
	[[nodiscard]] int synth() const { return synth_; } ///< -1: a sound that can't be played
	[[nodiscard]] juce::String presetName() const;
	[[nodiscard]] juce::String presetCount() const;
	[[nodiscard]] juce::String announced() const { return announced_; } ///< the last words given to the screen reader

	FrameButton& button(FrameButton::Kind kind, int synth = -1);
	Control& control(int knob) { return *controls_[size_t(knob)]; }
	Overlay& overlay() { return overlay_; }
	std::vector<Part*> stops(); ///< of Tab, in order
	void refresh();

	void paint(juce::Graphics& g) override;
	void paintOverChildren(juce::Graphics& g) override;
	bool keyPressed(juce::KeyPress const& key) override;
	void focusGained(FocusChangeType) override;
	void mouseDown(juce::MouseEvent const& e) override;
	bool isInterestedInFileDrag(juce::StringArray const& files) override;
	void fileDragEnter(juce::StringArray const& files, int x, int y) override;
	void fileDragExit(juce::StringArray const& files) override;
	void filesDropped(juce::StringArray const& files, int x, int y) override;
	std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;

private:
	void timerCallback() override;
	void place();
	[[nodiscard]] Headings headings() const;
	[[nodiscard]] juce::String fitting(std::function<std::string(Room)> const& words, float width) const;
	[[nodiscard]] bool isFresh() const; ///< whether what just happened still has the strip

	std::vector<std::unique_ptr<FrameButton>> buttons_;
	std::array<std::unique_ptr<Control>, kKnobs> controls_;
	Overlay overlay_{*this};
	Part* hovered_ = nullptr;
	Part* focused_ = nullptr;
	int synth_ = -2, changes_ = -1;
	std::vector<Place> map_;
	std::vector<MapShown::Cell> cells_;
	Headings headings_;
	Said said_;
	bool hadPutBack_ = false;
	juce::Image panel_;
	float panelScale_ = 0;

	int event_ = 0; ///< the number of the one that was shown last
	bool fresh_ = false;
	Part* freshHover_ = nullptr;
	Part* freshFocus_ = nullptr;
	juce::String announced_;

	bool modelMoves_ = false;
	uint32_t modelMovedAt_ = 0;
	juce::StringArray held_; ///< files over the window
	std::unique_ptr<juce::FileChooser> chooser_;
};

} // namespace deluq
