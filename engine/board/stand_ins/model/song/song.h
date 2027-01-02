// In place of the firmware's: the little of a song that a sound asks for, and the values that its parameters have
#pragma once
#include "definitions_cxx.hpp"
#include "io/midi/learned_midi.h"
#include "model/clip/clip.h"
#include "model/clip/clip_array.h"
#include "model/instrument/instrument.h"
#include "model/mod_controllable/mod_controllable_audio.h"
#include "model/note/note_locks.h"
#include "model/output.h"
#include "model/scale/musical_key.h"
#include "model/scale/note_set.h"
#include "model/scale/scale_change.h"
#include "model/sync.h"
#include "model/timeline_counter.h"
#include "modulation/params/param.h"
#include "modulation/params/param_manager.h"
#include "per_plugin.h"
#include "storage/flash_storage.h"
#include "util/d_string.h"

class Clip;
class InstrumentClip;
class Output;
class Sound;

// The screens' headers name them
enum SessionMacroKind : int8_t;
struct SessionMacro;

struct BackedUpParamManager {
	ModControllableAudio* modControllable;
	Clip* clip;
	ParamManager paramManager;
};

/// Its own values (paramManager) are the sound's here. A file's sound gives them to the song, for the clips to come; there are none.
class Song final : public TimelineCounter {
public:
	Song();
	/// Beats a minute
	void setTempo(double tempo);

	deluge::note_locks::Pool noteLocks;
	MusicalKey key;
	struct {
		StutterConfig stutterConfig;
	} globalEffectable;
	uint64_t timePerTimerTickBig;
	uint32_t divideByTimePerTimerTick;
	int32_t insideWorldTickMagnitude;
	int32_t insideWorldTickMagnitudeOffsetFromBPM = 0;

	[[nodiscard]] int32_t getInputTickMagnitude() const { return insideWorldTickMagnitude + insideWorldTickMagnitudeOffsetFromBPM; }
	float getTimePerTimerTickFloat() { return (float)timePerTimerTickBig / 4294967296; }
	uint32_t getTimePerTimerTickRounded() { return (timePerTimerTickBig + 2147483648uL) >> 32; }
	float calculateBPM();
	int32_t convertSyncLevelFromFileValueToInternalValue(int32_t fileValue);
	int32_t convertSyncLevelFromInternalValueToFileValue(int32_t internalValue);

	bool backUpParamManager(ModControllableAudio* modControllable, Clip* clip, ParamManagerForTimeline* paramManager,
	                        bool shouldStealExpressionParamsToo);
	struct {
		[[nodiscard]] int32_t search(uint32_t, int32_t) const { return 0; }
		[[nodiscard]] int32_t getNumElements() const { return 0; }
		[[nodiscard]] void* getElementAddress(int32_t) const { return nullptr; }
	} backedUpParamManagers;
	ParamManager* getBackedUpParamManagerPreferablyWithClip(ModControllableAudio* modControllable, Clip* clip,
	                                                        ParamManager* stealInto = nullptr);
	void ensureInaccessibleParamPresetValuesWithoutKnobsAreZero(Sound*) {} // for the song's clips

	void updateBPMFromAutomation(bool shouldUpdateDisplay = true);
	bool isOutputActiveInArrangement(Output* output);
	void getNoteLengthName(StringBuf& buffer, uint32_t noteLength, char const* notesString = "-notes",
	                       bool clarifyPerColumn = false) const;

	// Time doesn't run here
	[[nodiscard]] int32_t getLastProcessedPos() const override { return 0; }
	[[nodiscard]] uint32_t getLivePos() const override { return 0; }
	[[nodiscard]] int32_t getLoopLength() const override { return kMaxSequenceLength; }
	[[nodiscard]] bool isPlayingAutomationNow() const override { return false; }
	[[nodiscard]] bool backtrackingCouldLoopBackToEnd() const override { return false; }
	[[nodiscard]] int32_t getPosAtWhichPlaybackWillCut(ModelStackWithTimelineCounter const*) const override { return kMaxSequenceLength; }
	void getActiveModControllable(ModelStackWithTimelineCounter*) override { per_plugin::notHere("a song's own parameters"); }
	void expectEvent() override {}
	TimelineCounter* getTimelineCounterToRecordTo() override { return this; }
};

PER_PLUGIN(CurrentSong, Song*);
#define currentSong (per_plugin::own<CurrentSong>())
// None is ever being loaded beside the one there is
inline constexpr Song* preLoadedSong = nullptr;
inline constexpr bool preLoadedSongIsComplete = false;

Clip* getCurrentClip();
InstrumentClip* getCurrentInstrumentClip();
Output* getCurrentOutput();
