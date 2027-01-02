// In place of the firmware's: what a sound asks of the audio engine around it, for one sound that plays alone
#pragma once
#include "processing/engines/voice_culling.h"

#include "OSLikeStuff/scheduler_api.h"
#include "definitions_cxx.hpp"
#include "dsp/compressor/rms_feedback.h"
#include "dsp/envelope_follower/absolute_value.h"
#include "memory/fast_allocator.h"
#include "memory/object_pool.h"
#include "model/output.h"
#include "per_plugin.h"
#include "util/containers.h"
#include <cstdint>
#include <memory>

class LiveInputBuffer;
class SampleLowLevelReader;
class Sound;
class TimeStretcher;
class Voice;
class VoiceSample;

namespace AudioEngine {
#define logAction(string) logAudioAction(string, __FILE__, __LINE__)

using VoicePool = deluge::memory::ObjectPool<Voice, deluge::memory::fast_allocator>;

PER_PLUGIN(AudioSampleTimer, uint32_t);
PER_PLUGIN(NextVoiceState, uint32_t, 1);
PER_PLUGIN(TimeThereWasLastSomeReverb, uint32_t, 0x8FFFFFFF);
PER_PLUGIN(TimeLastSideChainHit, uint32_t, 2147483648u);
PER_PLUGIN(SizeLastSideChainHit, int32_t);
PER_PLUGIN(SideChainHitPending, int32_t); ///< the firmware has it in audio_engine.cpp
PER_PLUGIN(MustUpdateReverb, bool);
PER_PLUGIN(AudioRoutineLocked, bool);
PER_PLUGIN(NumHopsEnded, uint8_t);
inline constexpr per_plugin::Variable<AudioSampleTimer> audioSampleTimer;
inline constexpr per_plugin::Variable<NextVoiceState> nextVoiceState;
inline constexpr per_plugin::Variable<TimeThereWasLastSomeReverb> timeThereWasLastSomeReverb;
inline constexpr per_plugin::Variable<TimeLastSideChainHit> timeLastSideChainHit;
inline constexpr per_plugin::Variable<SizeLastSideChainHit> sizeLastSideChainHit;
inline constexpr per_plugin::Variable<MustUpdateReverb> mustUpdateReverbParamsBeforeNextRender;
inline constexpr per_plugin::Variable<AudioRoutineLocked> audioRoutineLocked;
inline constexpr per_plugin::Variable<NumHopsEnded> numHopsEndedThisRoutineCall;

// These never change here. cpuDireness: the firmware renders some sounds more simply when it is short of time; a computer never is
inline constexpr int32_t cpuDireness = 0;
inline constexpr bool renderInStereo = true;
inline constexpr bool micPluggedIn = false;
inline constexpr bool lineInPluggedIn = false;
inline constexpr uint32_t i2sRXBufferPos = 0;

/// The firmware's list of all sounds, which nothing here goes through
struct AllSounds {
	void push_back(Sound*) const {}
	friend void forget(AllSounds const&, Sound*) {}
};
inline constexpr AllSounds sounds;

void registerSideChainHit(int32_t strength);
inline void logAudioAction(char const*, char const*, int) {}
inline void routineWithClusterLoading(bool = false) {}
bool mayStartCacheWriteUnderLoad();
bool claimCacheWriteUnderLoad();
VoiceSample* solicitVoiceSample();
void voiceSampleUnassigned(VoiceSample* voiceSample);
TimeStretcher* solicitTimeStretcher();
void timeStretcherUnassigned(TimeStretcher* timeStretcher);
SampleLowLevelReader* solicitLoopCrossfadeReader();
void loopCrossfadeReaderUnassigned(SampleLowLevelReader* reader);
LiveInputBuffer* getOrCreateLiveInputBuffer(OscType inputType, bool mayCreate);
void feedReverbBackdoorForGrain(int index, q31_t value);
} // namespace AudioEngine
