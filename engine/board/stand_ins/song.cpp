// What the song and the playback around a sound do, for one sound that plays alone. What is the firmware's is as in its song.cpp,
// playback_handler.cpp, audio_engine.cpp and deferred_note_ons.cpp.
#include "model/song/song.h"
#include "model/clip/deferred_note_ons.h"
#include "model/model_stack.h"
#include "model/sample/sample_playback_guide.h"
#include "playback/playback_handler.h"
#include "processing/engines/audio_engine.h"
#include "processing/sound/sound.h"
#include <algorithm>
#include <cmath>

Song::Song() : insideWorldTickMagnitude(FlashStorage::defaultMagnitude) {
	setTempo(120);
}
void Song::setTempo(double tempo) {
	double const samples = 110250 / std::clamp(tempo, 1.0, 10000.0) / double(1 << insideWorldTickMagnitude);
	timePerTimerTickBig = uint64_t(std::llround(samples * 4294967296.0));
	divideByTimePerTimerTick = ((uint64_t)1 << 63) / ((timePerTimerTickBig * 3) >> 1);
}
float Song::calculateBPM() {
	return (float)110250 / (getTimePerTimerTickFloat() * ((uint32_t)1 << insideWorldTickMagnitude));
}
int32_t Song::convertSyncLevelFromFileValueToInternalValue(int32_t fileValue) {
	return fileValue == 0 ? 0 : std::clamp<int32_t>(fileValue + 1 - getInputTickMagnitude(), 1, 9);
}
int32_t Song::convertSyncLevelFromInternalValueToFileValue(int32_t internalValue) {
	return internalValue == 0 ? 0 : std::max<int32_t>(internalValue - 1 + getInputTickMagnitude(), 1);
}
bool Song::backUpParamManager(ModControllableAudio* modControllable, Clip*, ParamManagerForTimeline* from, bool expressionToo) {
	if (from->containsAnyMainParamCollections()) {
		modControllable->bindPresetValues(from);
		paramManager.destructAndForgetParamCollections();
		paramManager.stealParamCollectionsFrom(from, expressionToo);
	}
	return true;
}
ParamManager* Song::getBackedUpParamManagerPreferablyWithClip(ModControllableAudio*, Clip*, ParamManager* stealInto) {
	if (stealInto != nullptr) {
		per_plugin::notHere("a clip that takes the song's values");
	}
	return &paramManager;
}

// ---- playback: the song's clock doesn't run, so that a tick is as long as the tempo has it and none comes
PlaybackHandler::PlaybackHandler() {
	playbackState = 0;
	recording = RecordingMode::OFF;
	ticksLeftInCountIn = 0;
	lastSwungTickActioned = 0;
}
uint32_t PlaybackHandler::getTimePerInternalTick() {
	return currentSong->getTimePerTimerTickRounded();
}
uint64_t PlaybackHandler::getTimePerInternalTickBig() {
	return currentSong->timePerTimerTickBig;
}
uint32_t PlaybackHandler::getTimePerInternalTickInverse(bool) {
	return currentSong->divideByTimePerTimerTick;
}
bool PlaybackHandler::isCurrentlyRecording() {
	return false;
}

// ---- a note starts when it comes: the firmware puts it off only when it is short of time
namespace DeferredNoteOns {
void startVoice(ModelStackWithSoundFlags* modelStack, Sound& sound, VoiceStart const& start) {
	sound.invertReversed = start.invertReversed;
	sound.noteOnPostArpeggiator(modelStack, start.noteCodePreArp, start.noteCodePostArp, start.velocity, start.mpeValues,
	                            start.sampleSyncLength, start.ticksLate, start.samplesLate, start.fromMIDIChannel, start.noteMightBeConstant);
}
void forgetNoteOff(Sound const*, int32_t) {
}
void forgetSound(Sound const*) {
}
} // namespace DeferredNoteOns

// ---- every voice has two of these, and only one of samples uses them
SamplePlaybackGuide::SamplePlaybackGuide() {
}
void SamplePlaybackGuide::setupPlaybackBounds(bool) {
	per_plugin::notHere("SamplePlaybackGuide::setupPlaybackBounds");
}

void AudioEngine::registerSideChainHit(int32_t strength) {
	auto& pending = per_plugin::own<SideChainHitPending>();
	pending = combineHitStrengths(strength, pending);
}
