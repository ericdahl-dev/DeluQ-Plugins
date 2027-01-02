// A sound of the board's engine (engine/board) with all that it works with: what is global on the board is one set here.
#pragma once
#include "../DeluqEngine.h"
#include "model/model_stack.h"
#include "model/song/song.h"
#include "modulation/arpeggiator.h"
#include "per_plugin.h"
#include "processing/sound/sound.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <limits>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace deluq::board {

/// What the firmware's SoundInstrument adds to a Sound, as far as it's needed: the keys and the arpeggiator
class KeyedSound final : public Sound {
public:
	~KeyedSound() override { killAllVoices(); } // as the firmware before it deletes one: a voice's end asks for the arpeggiator
	ArpeggiatorSettings* getArpSettings(InstrumentClip* = nullptr) override { return &arpSettings; }
	ArpeggiatorBase* getArp() override { return &arpeggiator; }
	bool readTagFromFile(Deserializer&, char const*) override { return false; }
	void monophonicExpressionEvent(int32_t value, int32_t dimension) override {
		expressionSourcesChangedAtSynthLevel[dimension] = true;
		monophonicExpressionValues[dimension] = value;
	}

	Arpeggiator arpeggiator;
	ArpeggiatorSettings arpSettings;
};

enum class Refusal {
	None,
	NotHere, ///< a sound, but of a kind that this build can't play
	Effect,  ///< a synth's sound with an effect that this build hasn't
	Damaged,
};

// The settings of a plain sound that can be turned, in the table's order
inline constexpr int kSettings = 8;
std::vector<Setting> settingTable();
std::string settingText(int setting, int32_t value);

/// As the board writes a track to a file (DeluQ's track_tap.cpp)
inline int32_t loud(int32_t sample) {
	using Limits = std::numeric_limits<int32_t>;
	return int32_t(std::clamp<int64_t>(int64_t(sample) * 16, Limits::min(), Limits::max()));
}

/// One sound, from a preset's text to its samples. Made and freed off the audio thread; only one thread at a time works on it.
class Playing {
public:
	/// Takes memory. Null if the text is refused. `plain`: a plain sound of the Deluge's own is taken too; `missing` names what of it isn't
	/// here.
	static std::unique_ptr<Playing> read(std::string_view text, bool plain, Refusal& why, std::string& missing);
	~Playing();

	/// The sound's file as the firmware writes it. Only for a sound that never played: playing changes what a file holds.
	std::string write();
	/// With these settings; for one of the six synths the knobs are there
	std::string write(std::array<int32_t, kSettings> const& turned);

	/// What the functions below need around them, once for several calls
	class Use {
	public:
		explicit Use(Playing& playing) : use_(playing.set_) {}

	private:
		per_plugin::Use use_;
	};

	// ---- a plain sound's settings. Another thread turns them and never waits: of two turns between two blocks the last one counts.
	[[nodiscard]] bool isPlain() const { return plain_; }
	[[nodiscard]] std::array<int32_t, kSettings> settings() const {
		std::array<int32_t, kSettings> all;
		for (int i = 0; i < kSettings; i++) {
			all[size_t(i)] = setting(i);
		}
		return all;
	}
	[[nodiscard]] int32_t setting(int setting) const { return turned_[size_t(setting)].load(std::memory_order_relaxed); }
	void turn(int setting, int32_t value) {
		turned_[size_t(setting)].store(value, std::memory_order_relaxed);
		waiting_.fetch_or(1u << setting, std::memory_order_release);
	}

	// ---- for the audio thread, in a Use
	/// The settings that were turned since
	void takeTurns() {
		if (waiting_.load(std::memory_order_relaxed) != 0) {
			uint32_t const waiting = waiting_.exchange(0, std::memory_order_acquire);
			for (int i = 0; i < kSettings; i++) {
				if ((waiting >> i & 1) != 0) {
					put(i, setting(i));
				}
			}
		}
	}
	void noteOn(int note, int velocity);
	void noteOff(int note);
	void allNotesOff();
	void allSoundOff();
	void expression(int32_t value, int dimension);
	void tempo(double beatsPerMinute);
	/// The sound as it goes to a track; the board's file of a track is this times 16
	void render(std::span<StereoSample> out);
	KeyedSound& sound() { return inside_->sound; }
	ParamManagerForTimeline& values() { return inside_->song.paramManager; }

private:
	Playing() = default;
	Refusal load(std::string_view text, bool plain);
	ModelStackWithThreeMainThings* stack(char* memory);
	void put(int setting, int32_t value);
	[[nodiscard]] int32_t inSound(int setting);

	struct Inside {
		Inside() { currentSong = &song; }
		Song song;
		KeyedSound sound;
	};
	per_plugin::Set set_;
	std::unique_ptr<Inside> inside_;
	double beatsPerMinute_ = 120;
	bool plain_ = false;
	std::array<std::atomic<int32_t>, kSettings> turned_{};
	std::atomic<uint32_t> waiting_ = 0; ///< a bit for each setting
};

} // namespace deluq::board
