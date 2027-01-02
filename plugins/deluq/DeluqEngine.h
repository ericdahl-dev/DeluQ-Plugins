// The one way from DeluQ's shell and windows to the engine that makes its sound. Nothing in plugins/deluq includes a header of the engine's
// or of common/ but what lies behind this one; tests/interface/check.py holds that. Behind it is firmware13/, which drives the engine of the
// Deluge firmware 1.3 with DeluQ's six synths.
//
// A second engine is a folder beside firmware13/ that defines the functions at the end of this file: board/, with the engine that the board
// has, for tests. CMake gives the targets one folder's sources or the other's (sources.cmake). Not both in one program: they have files and
// names in common.
#pragma once
#include <array>
#include <cstdint>
#include <functional>
#include <juce_audio_basics/juce_audio_basics.h>
#include <memory>
#include <span>
#include <string>
#include <string_view>

namespace deluq {

inline constexpr int kKnobs = 8;
inline constexpr int kSynths = 6;

/// Where each knob stands, as a file has it; kUnset for one that plays the sound's own value.
using Positions = std::array<int32_t, kKnobs>;
inline constexpr int32_t kUnset = 1;

/// Samples that came with a set. Only the engine knows what is in there.
using Assets = std::shared_ptr<void const>;

enum class Read {
	Ok,
	NotOurs, ///< a preset, but for none of the six synths
	Damaged, ///< or no preset at all
};

/// A sound that was just read, before the audio thread can have it.
struct Loaded {
	uint32_t sound = 0;         ///< its number, another one for each load: kSounds of them, then from 0 again
	int synth = -1;             ///< 0 to 5
	Positions positions{};
	std::string engine, record; ///< for Synth::load()
};
inline constexpr uint32_t kSounds = (1u << 28) - 1;

/// The eight knobs as the engine reads them. It asks when it needs them and isn't told, so that what it plays is never older than its block.
class Controls {
public:
	struct Control {
		float value = 0.5f; ///< 0 to 1
		bool set = false;   ///< otherwise the sound's own value plays
		uint32_t sound = 0; ///< the sound it is for; for another it waits
	};
	virtual ~Controls() = default;
	/// For the audio thread, at the start of a block and where a new sound begins: no lock, no memory.
	[[nodiscard]] virtual Control control(int knob) const = 0;

	// For a file, on any other thread
	[[nodiscard]] virtual Positions positions() const = 0;
	[[nodiscard]] virtual bool changed() const = 0; ///< one differs from the sound as it was read
	[[nodiscard]] virtual bool turned() const = 0;  ///< one is set by the player's hand
};

/// A setting of one of the Deluge's own sounds. The names are for the trial and may change: no host has them.
struct Setting {
	std::string id; ///< as the Deluge's files name it
	std::string name, group;
	int choices = 0; ///< 0: any value
	bool bipolar = false;
};

/// Makes the sound of one plugin. The audio thread calls midi(), tempo() and render(), a few times a block and never once a sample; all else is for the other threads, may lock
/// and may take memory.
class Engine {
public:
	virtual ~Engine() = default;

	// ---- a sound from a preset's text, or from a set's
	/// `loaded` is called before the audio thread can have the sound. A refused text changes nothing but lastError(). `silent`: the sound
	/// only stands in for one that can't be played, and no note of it starts.
	virtual Read load(std::string_view text, Assets const& assets, std::string_view name, bool silent,
	                  std::function<void(Loaded const&)> const& loaded) = 0;
	/// Takes a set's bytes apart into the text and the samples for load().
	virtual bool open(void const* state, int size, std::string& text, Assets& assets) = 0;
	[[nodiscard]] virtual std::string name() const = 0;
	[[nodiscard]] virtual std::string lastError() const = 0;

	// ---- notes, tempo and a block
	/// Before audio runs. Gives the latency in samples.
	virtual int prepare(double rate, int frames) = 0;
	virtual void release() = 0;
	[[nodiscard]] virtual int latency() const = 0;
	[[nodiscard]] virtual double tailSeconds() const = 0;
	/// A note or a controller `at` so many samples into the block that render() makes next. bytes: 1 to 3, no SysEx.
	virtual void midi(int at, uint8_t const* bytes, int size) = 0;
	/// Where the host's song is.
	virtual void tempo(juce::AudioPlayHead* host) = 0;
	virtual void render(float* left, float* right, int frames) = 0;

	// ---- the sound as text again
	virtual std::string preset() = 0;
	/// What a set saves: the preset, what is around it and its samples. `more`: attributes of the shell's own, each with a space before it.
	virtual void save(juce::MemoryBlock& state, std::string_view more) = 0;

	// ---- the Deluge's own sounds, as a trial (tests/board_synth): an engine that hasn't them does nothing here
	/// From now on load() takes them too, as far as the engine has them. Before any load. DeluQ doesn't ask for it: its window has no page
	/// for them. Loaded::synth is -1 for one.
	virtual void takeDelugeSounds() {}
	/// The settings of such a sound, the same for the engine's whole life. The functions below count them from 0. They are of the sound that
	/// was loaded last, which may not play yet; for one of the six synths they say 0 and do nothing. Not for the audio thread.
	[[nodiscard]] virtual std::span<Setting const> settings() const { return {}; }
	/// As the file has it, over all an int32 holds, or a choice's number
	[[nodiscard]] virtual int32_t setting(int) const { return 0; }
	virtual void set(int, int32_t) {}
	/// As the Deluge shows it: 0 to 50, or the choice's name
	[[nodiscard]] virtual std::string settingText(int, int32_t) const { return {}; }
	/// Another number after each load
	[[nodiscard]] virtual uint32_t settingsVersion() const { return 0; }
};

/// One of the places of a knob that is a map of models.
struct Place {
	std::string group, name, line;
};

/// One of the six synths as it is asked for names, texts and places, and never plays. Not for two threads at once.
class Synth {
public:
	struct Knob {
		std::string name; ///< empty for one it has no use for
		bool bipolar = false;
		int choices = 0; ///< 0: any place
	};
	virtual ~Synth() = default;
	/// As in Loaded; without a name there is no synth.
	virtual void load(std::string const& engine, std::string const& record) = 0;
	[[nodiscard]] virtual bool isThere() const = 0;
	virtual void turn(Positions const& positions) = 0;

	[[nodiscard]] virtual Knob knob(int knob) const = 0;
	[[nodiscard]] virtual std::string text(int knob, int32_t position) const = 0;
	/// With the knob's name: "CUTOFF 442 Hz".
	[[nodiscard]] virtual std::string textForHost(int knob, int32_t position) const = 0;
	/// Where the sound itself has it.
	[[nodiscard]] virtual int32_t position(int knob) const = 0;
	[[nodiscard]] virtual bool isIdle(int knob) const = 0; ///< it changes nothing with the sound as it is
	[[nodiscard]] virtual std::string whyIdle(int knob) const = 0;

	/// The first knob's places; 0 for a synth whose first knob is no map.
	[[nodiscard]] virtual int places() const = 0;
	[[nodiscard]] virtual Place place(int place) const = 0;
	[[nodiscard]] virtual int placeOf(int32_t position) const = 0;
	[[nodiscard]] virtual int32_t placePosition(int place) const = 0;

	[[nodiscard]] virtual int setting(int page, int slot) const = 0;
	[[nodiscard]] virtual std::string settingText(int page, int slot) const = 0;
};

// ---- what an engine's folder defines

/// `controls` outlives it.
std::unique_ptr<Engine> makeEngine(Controls const& controls);
std::unique_ptr<Synth> makeSynth();
/// A preset's text as the engine writes it; empty if it can't be read.
std::string rewritten(std::string_view text);
/// As the window's tabs name them: FM1-8P, 303, MINI, DRUM, RXL, M24.
char const* synthName(int synth);
/// Whether a file's name for a synth is one of the six.
bool isSynth(char const* savedName);

// A host stores automation by these (engine/hosted/README.md, "Numbers for a host", which rules): never changed.
int knobNumber(int knob);
char const* knobName(int knob);
/// A host's value, 0 to 1, as a knob's position, and back.
int32_t positionOf(float hostValue);
float hostValueOf(int32_t position);

} // namespace deluq
