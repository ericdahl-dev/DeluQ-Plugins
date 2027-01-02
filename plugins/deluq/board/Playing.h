// A sound of the board's engine (engine/board) with all that it works with: what is global on the board is one set here.
#pragma once
#include "model/model_stack.h"
#include "model/song/song.h"
#include "modulation/arpeggiator.h"
#include "per_plugin.h"
#include "processing/sound/sound.h"
#include <memory>
#include <span>
#include <string>
#include <string_view>

namespace deluq::board {

/// What the firmware's SoundInstrument adds to a Sound, as far as it's needed: the keys and the arpeggiator
class KeyedSound final : public Sound {
public:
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

/// One sound, from a preset's text to its samples. Made and freed off the audio thread; only one thread at a time works on it.
class Playing {
public:
	/// Takes memory. Null if the text is refused. `plain`: a plain sound of the Deluge's own is taken too; `missing` names what of it isn't
	/// here.
	static std::unique_ptr<Playing> read(std::string_view text, bool plain, Refusal& why, std::string& missing);
	~Playing();

	/// What the functions below need around them, once for several calls
	class Use {
	public:
		explicit Use(Playing& playing) : use_(playing.set_) {}

	private:
		per_plugin::Use use_;
	};

	// ---- for the audio thread, in a Use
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

	struct Inside {
		Inside() { currentSong = &song; }
		Song song;
		KeyedSound sound;
	};
	per_plugin::Set set_;
	std::unique_ptr<Inside> inside_;
	double beatsPerMinute_ = 120;
};

} // namespace deluq::board
