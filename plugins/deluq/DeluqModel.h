// What DeluQ's window shows and does, without a window: which synth and preset play, the last sound of each synth, what Put back brings,
// what a set saves, and the player's hand on the eight knobs. Tests drive it as the window does.
//
// Everything here is for the message thread or for a host that saves and loads from a thread of its own; it takes a lock. Nothing here is
// the audio thread's.
#pragma once
#include "DeluqAsked.h"
#include "DeluqWords.h"
#include "definitions_cxx.hpp"
#include <juce_events/juce_events.h>
#include <mutex>
#include <optional>

namespace deluge::vst {
class SynthProcessor;
struct ParsedPatchState;
class VstSound;
struct EmbeddedAssetArchive;
} // namespace deluge::vst
class ParamManagerForTimeline;

namespace deluq {

inline constexpr int kSynths = 6;
/// As the window's tabs name them: FM1-8P, 303, MINI, DRUM, RXL, M24.
char const* synthName(int synth);

/// A sound that can come back.
struct Sound {
	int synth = -1;
	int preset = -1; ///< which of presets() it is; -1: a file, or a set's own
	bool file = false; ///< it was loaded from a file
	bool fromSet = false; ///< it came with a set, or with another state of the host's
	std::string name = {}, model = {};
	std::string xml = {}; ///< the state a set would have, so with its set knobs and what is around the sound
	Whose whose{};
};

class Model final : private juce::Timer {
public:
	Model(deluge::vst::SynthProcessor& plugin, Knobs& knobs, Asked& asked);
	~Model() override;

	// ---- what the player does
	void chooseSynth(int synth);
	void choosePreset(int preset); ///< of presets(); nothing for a number that none has
	void step(int by);             ///< within the synth; after the last the first
	Refusal loadFile(juce::File const& file);
	Error load(std::string_view xml, std::string_view name);
	Refusal dropFiles(juce::StringArray const& files);
	void putBack();
	/// The sound this version can't play, which was put aside.
	void bringSetsOwn();
	void closeRefusal();

	/// One hold of a knob: begin, any number of turns, end. For M24's MODEL the end is what lets go of the other knobs.
	void begin(int knob);
	void turn(int knob, float value);
	void end(int knob);
	/// Another of M24's models, by its place on the map: a hold of MODEL in one.
	void chooseModel(int place);
	/// Back to the preset's own value.
	void letGo(int knob);

	// ---- what the host does
	using Assets = std::shared_ptr<deluge::vst::EmbeddedAssetArchive const>;
	void hostLoads(std::string_view xml, Assets assets, juce::MemoryBlock const& state);
	/// True if the set gets the state it came with, since this version can't play its sound.
	bool saveAsItCame(juce::MemoryBlock& state) const;

	// ---- what the window shows
	[[nodiscard]] int synth() const; ///< -1: a sound this version can't play
	[[nodiscard]] int preset() const;
	[[nodiscard]] bool isFile() const;
	[[nodiscard]] std::string name() const;
	[[nodiscard]] Shown knob(int knob) const { return asked_.shown(knob, knobs_); }
	[[nodiscard]] std::optional<Sound> lastOf(int synth) const; ///< for a synth that isn't shown
	[[nodiscard]] Event event() const;
	[[nodiscard]] std::optional<Offer> offer() const;
	[[nodiscard]] bool setsOwnIsAside() const;
	[[nodiscard]] Asked const& asked() const { return asked_; }
	[[nodiscard]] int mapPlace() const { return asked_.mapPlaceNow(knobs_); }
	/// Which preset step() goes to.
	[[nodiscard]] int neighbor(int by) const;
	/// Another number whenever a sound was loaded or put aside.
	[[nodiscard]] int changes() const;

	/// While one lives no action of the window's is half done: for a save, on whatever thread. Taken before the plugin's own locks.
	[[nodiscard]] std::unique_lock<std::recursive_mutex> whole() const { return std::unique_lock(mutex_); }

	/// The window's width in the units of a screen, kept with the set.
	[[nodiscard]] int windowWidth() const { return windowWidth_.load(); }
	void setWindowWidth(int width) { windowWidth_.store(width); }
	/// The attribute that a set has for it; nothing for the first width, so that a set without it stays as it was.
	[[nodiscard]] std::string windowAttribute() const;
	static constexpr int kFirstWidth = 900;

	/// What has to be done by time: a host told again, places after the host has moved MODEL. The timer calls it.
	void tick();

private:
	struct Kept {
		Sound sound = {};
		Loss loss = {};
		int order = 0;
		bool byModel = false;
	};
	struct Unplayable { ///< a sound for a synth this version doesn't have
		juce::MemoryBlock state = {};
		int width = 0; ///< the window's as the state has it, or as it was when the state came
		int order = 0;
	};

	/// One action: it holds the lock, and tells the host what came of it once the lock is free, since a host may wait for a save on
	/// another thread before it answers.
	class Act {
	public:
		explicit Act(Model& model);
		~Act();
		Act(Act const&) = delete;
		Act& operator=(Act const&) = delete;

	private:
		Model& model_;
	};
	enum class ForHost { Begin, Tell, TellAlways, End };
	void forHost(int knob, ForHost what) { forHost_.emplace_back(knob, what); }

	void timerCallback() override { tick(); }
	[[nodiscard]] std::optional<Sound> now() const; ///< what plays, to come back to; none if this version can't play it
	Error play(Sound const& sound, Assets const& assets = {});
	/// Loads it for its synth. The sound it replaces is that synth's last, and any other that plays stays under its tab.
	Error replaceWith(Sound const& sound, Event::Kind how, Assets const& assets = {});
	void playSilence(Unplayable&& sound);
	void putAside();
	void say(Event event);
	void refuse(Refusal why, std::string file);
	[[nodiscard]] std::string modelName() const;
	[[nodiscard]] std::string stateText() const;
	void letOthersGo(Sound const& before);

	deluge::vst::SynthProcessor& plugin_;
	Knobs& knobs_;
	Asked& asked_;
	mutable std::recursive_mutex mutex_;

	int synth_ = -1, preset_ = -1;
	bool file_ = false, fromSet_ = false;
	std::array<std::optional<Sound>, kSynths> last_;
	std::optional<Kept> kept_;
	std::optional<Unplayable> plays_; ///< the state whose sound this version can't play, while it is the set's
	std::optional<Unplayable> aside_;
	Event event_;
	int order_ = 0;
	int changes_ = 0;

	int acts_ = 0;                                 ///< how deep Act is
	std::vector<std::pair<int, ForHost>> forHost_; ///< in this order, when the outermost ends

	std::optional<Sound> beforeModel_; ///< while MODEL is held
	std::vector<float> chosenModels_;  ///< by the window in this hold
	Knob::Word modelBefore_;
	int modelTold_ = -1; ///< the model whose places the host was told
	int modelSeen_ = -1; ///< and the one that MODEL stood at when it was looked at last
	uint32_t modelSeenAt_ = 0;
	std::atomic<int> windowWidth_{kFirstWidth};
};

} // namespace deluq
