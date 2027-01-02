#include "Playing.h"
#include "PlainSound.h"
#include "definitions_cxx.hpp"
#include "files.h"
#include "gui/menu_item/value_scaling.h"
#include "hosted/hosted_slot.h"
#include "model/mod_controllable/filters/filter_config.h"
#include "model/voice/voice.h"
#include "modulation/params/param.h"
#include "modulation/params/param_set.h"
#include "modulation/patch/patch_cable_set.h"
#include "processing/engines/audio_engine.h"
#include "storage/storage_manager.h"
#include "util/functions.h"
#include <algorithm>
#include <array>
#include <cstddef>
#include <mutex>

namespace deluq::board {
namespace {
// The engine cuts its renders so too: SSI_TX_BUFFER_NUM_SAMPLES is the most it has room for
constexpr size_t kMost = 64;
static_assert(kMost <= SSI_TX_BUFFER_NUM_SAMPLES);

// What the firmware works out as it starts, and the table that all 303s share, which the first one made writes: two at once would both
void makeSharedTables() {
	static std::once_flag once;
	std::call_once(once, [] {
		functionsInit();
		hosted::Slot slot;
		slot.set(hosted::Kind::BASS_303);
	});
}

// The grain takes a second of audio from the memory for samples. And the firmware gives back either with `delete`, which on the Deluge is its
// own memory's and here the computer's. As it makes them while it reads, they have to be seen before.
namespace params = deluge::modulation::params;
constexpr int kMode = 0; // the filter's mode, which is no parameter
constexpr int kModes = kNumLPFModes + 1; // as the Deluge's menu offers them for a synth: Off last
struct Turnable {
	int param;
	char const *name, *group;
};
constexpr Turnable kTable[kSettings] = {
    {-1, "Mode", "Filter"},
    {params::LOCAL_LPF_FREQ, "Frequency", "Filter"},
    {params::LOCAL_LPF_RESONANCE, "Resonance", "Filter"},
    {params::LOCAL_ENV_0_ATTACK, "Attack", "Envelope 1"},
    {params::LOCAL_ENV_0_DECAY, "Decay", "Envelope 1"},
    {params::LOCAL_ENV_0_SUSTAIN, "Sustain", "Envelope 1"},
    {params::LOCAL_ENV_0_RELEASE, "Release", "Envelope 1"},
    {params::GLOBAL_VOLUME_POST_FX, "Volume", "Sound"},
};

bool hasMissingEffect(std::string_view text) {
	constexpr std::string_view kTag = "modFXType";
	for (size_t at = text.find(kTag); at != text.npos; at = text.find(kTag, at + 1)) {
		size_t const value = text.find_first_not_of(" \t\r\n=\"'>", at + kTag.size());
		if (value != text.npos && (text.substr(value).starts_with("grainFX") || text.substr(value).starts_with("trio"))) {
			return true;
		}
	}
	return false;
}
} // namespace

std::vector<Setting> settingTable() {
	std::vector<Setting> table;
	for (auto const& one : kTable) {
		table.push_back({.id = one.param < 0 ? "lpfMode" : params::paramNameForFile(params::Kind::PATCHED, params::ParamType(one.param)),
		                 .name = one.name,
		                 .group = one.group,
		                 .choices = one.param < 0 ? kModes : 0});
	}
	return table;
}
std::string settingText(int setting, int32_t value) {
	return setting == kMode ? lpfTypeToString(optionToLPFMode(value, true)) : std::to_string(computeCurrentValueForStandardMenuItem(value));
}

// On the audio thread, or on a sound that no other thread has: nothing here takes memory
void Playing::put(int setting, int32_t value) {
	if (setting == kMode) { // as the Deluge's menu does
		inside_->sound.lpfMode = optionToLPFMode(value, true);
		return;
	}
	alignas(std::max_align_t) char memory[MODEL_STACK_MAX_SIZE];
	auto* const param = stack(memory)->getPatchedAutoParamFromId(kTable[setting].param);
	param->autoParam->setCurrentValueWithNoReversionOrRecording(param, value);
}
int32_t Playing::inSound(int setting) {
	return setting == kMode ? lpfModeToOption(inside_->sound.lpfMode, true)
	                        : values().getPatchedParamSet()->params[kTable[setting].param].getCurrentValue();
}

// As the Deluge saves a preset: storage_manager.cpp (createXMLFile()), output.cpp and sound_instrument.cpp
std::string Playing::write() {
	Use const use(*this);
	XMLSerializer writer;
	writer.write("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n");
	writer.writeOpeningTagBeginning("sound", true);
	writer.writeFirmwareVersion();
	writer.writeEarliestCompatibleFirmwareVersion("4.1.0-alpha");
	auto& sound = inside_->sound;
	sound.Sound::writeToFile(writer, false, &values(), &sound.arpSettings, nullptr);
	writer.writeClosingTag("sound", true, true);
	return writer.closeFileAfterWriting() == Error::NONE ? std::move(writtenText()) : std::string();
}
std::string Playing::write(std::array<int32_t, kSettings> const& turned) {
	static_assert(kSettings == kKnobs);
	Use const use(*this);
	for (int i = 0; i < kSettings; i++) {
		if (plain_) {
			put(i, turned[size_t(i)]);
			continue;
		}
		alignas(std::max_align_t) char memory[MODEL_STACK_MAX_SIZE];
		auto* const param = stack(memory)->getUnpatchedAutoParamFromId(params::UNPATCHED_HOSTED_1 + i);
		param->autoParam->setCurrentValueWithNoReversionOrRecording(param, turned[size_t(i)]);
	}
	return write();
}

std::unique_ptr<Playing> Playing::read(std::string_view text, bool plain, Refusal& why, std::string& missing) {
	std::string_view name;
	Kind const kind = kindOf(text, name);
	missing = name;
	bool const hosted = text.find("hostedEngine") != text.npos;
	if (!hosted && (kind != Kind::Plain || !plain)) {
		why = kind == Kind::Damaged ? Refusal::Damaged : Refusal::NotHere;
		return nullptr;
	}
	makeSharedTables();
	std::unique_ptr<Playing> playing(new Playing);
	try {
		why = playing->load(text, !hosted);
	} catch (...) { // the engine throws when it is out of memory
		why = Refusal::Damaged;
	}
	return why == Refusal::None ? std::move(playing) : nullptr;
}

Playing::~Playing() {
	Use const use(*this);
	inside_.reset();
}

ModelStackWithThreeMainThings* Playing::stack(char* memory) {
	return setupModelStackWithThreeMainThingsButNoNoteRow(memory, &inside_->song, &inside_->sound, nullptr, &values());
}

// As the board loads a song with this sound in it: storage_manager.cpp, song.cpp (resolveLoadedDistortionModes(), convertLegacyParams())
// and sound_instrument.cpp (setupPatching())
Refusal Playing::load(std::string_view text, bool plain) {
	if (hasMissingEffect(text)) {
		return Refusal::Effect;
	}
	Use const use(*this);
	inside_ = std::make_unique<Inside>();
	per_plugin::own<Voice::SoundsAtOnce>() = true; // as DeluQ's host sets it: a voice sounds from the render its note starts in
	auto& [song, sound] = *inside_;
	alignas(std::max_align_t) char memory[MODEL_STACK_MAX_SIZE];
	{
		XMLDeserializer reader;
		activeDeserializer = &reader;
		textToRead() = text;
		Error error = reader.openXMLFile(nullptr, "sound", "synth");
		if (error == Error::NONE) {
			auto* const where = setupModelStackWithSong(memory, &song)->addTimelineCounter(nullptr)->addModControllableButNoNoteRow(&sound);
			error = sound.Sound::readFromFile(reader, where, 0, &sound.arpSettings);
		}
		activeDeserializer = nullptr;
		if (error != Error::NONE || !values().containsAnyMainParamCollections()) {
			return Refusal::Damaged;
		}
	}
	auto const isPlain = [](Source const& source) { return source.oscType <= OscType::SAW && source.oscType != OscType::ANALOG_SQUARE; };
	if (plain ? sound.hosted_ || sound.synthMode != SynthMode::SUBTRACTIVE || !std::ranges::all_of(sound.sources, isPlain) : !sound.hosted_) {
		return Refusal::NotHere; // the Deluge's other synths: their voices need more of the firmware than is here
	}

	sound.outputMidiChannel = MIDI_CHANNEL_NONE; // a plugin plays, and sends no notes on
	sound.resolveLoadedDistortionMode(&values());
	sound.resolveLoadedDistortionMode(nullptr);
	if (sound.legacyConversions != 0) {
		uint32_t const tick = song.divideByTimePerTimerTick;
		ModControllableAudio::detachPresetValues(&values());
		sound.convertLegacyParams(values(), tick, kMaxSequenceLength);
		sound.convertLegacyPresets(tick);
		sound.bindPresetValues(&values());
		sound.legacyConversions = 0;
	}
	sound.ensureInaccessibleParamPresetValuesWithoutKnobsAreZeroWithMinimalDetails(&values());
	auto* const cables = values().getPatchCableSet(stack(memory));
	static_cast<PatchCableSet*>(cables->paramCollection)->setupPatching(cables);
	sound.patcher.performInitialPatching(sound, values());
	sound.expressionSourcesChangedAtSynthLevel.set();
	plain_ = plain;
	for (int i = 0; plain && i < kSettings; i++) {
		turned_[size_t(i)] = inSound(i);
	}
	return Refusal::None;
}

void Playing::noteOn(int note, int velocity) {
	static constexpr std::array<int16_t, kNumExpressionDimensions> kLevel{};
	alignas(std::max_align_t) char memory[MODEL_STACK_MAX_SIZE];
	auto& sound = inside_->sound;
	sound.Sound::noteOn(stack(memory), &sound.arpeggiator, note, kLevel.data(), 0, 0, 0, velocity, 16);
}
void Playing::noteOff(int note) {
	alignas(std::max_align_t) char memory[MODEL_STACK_MAX_SIZE];
	auto& sound = inside_->sound;
	sound.Sound::noteOff(stack(memory), &sound.arpeggiator, note);
}
void Playing::allNotesOff() {
	alignas(std::max_align_t) char memory[MODEL_STACK_MAX_SIZE];
	auto& sound = inside_->sound;
	sound.Sound::allNotesOff(stack(memory), &sound.arpeggiator);
}
void Playing::allSoundOff() {
	inside_->sound.killAllVoices();
	inside_->sound.arpeggiator.reset();
}
void Playing::expression(int32_t value, int dimension) {
	inside_->sound.monophonicExpressionEvent(value, dimension);
}
void Playing::tempo(double beatsPerMinute) {
	if (beatsPerMinute != beatsPerMinute_) {
		beatsPerMinute_ = beatsPerMinute;
		inside_->song.setTempo(beatsPerMinute);
	}
}

// As audio_engine.cpp and SoundInstrument::renderOutput()
void Playing::render(std::span<StereoSample> out) {
	hosted::InAudioRoutine const here;
	auto& sound = inside_->sound;
	while (!out.empty()) {
		auto const piece = out.first(std::min(out.size(), kMost));
		out = out.subspan(piece.size());
		std::fill(piece.begin(), piece.end(), StereoSample{0, 0});
		// What the sound sends to the reverb ends here: the board's reverb isn't in this build
		alignas(64) std::array<int32_t, kMost> reverb{};
		int32_t const hit = per_plugin::own<AudioEngine::SideChainHitPending>();
		if (hit != 0) {
			AudioEngine::timeLastSideChainHit = AudioEngine::audioSampleTimer;
			AudioEngine::sizeLastSideChainHit = hit;
		}
		if (sound.skippingRendering) {
			sound.compressor.reset();
			sound.compressor.gainReduction = 0;
		}
		else {
			alignas(std::max_align_t) char memory[MODEL_STACK_MAX_SIZE];
			constexpr int32_t kReverbAmountAdjust = (1 << 27) >> 1; // Song::renderAudio()'s, half of the sound's own level
			sound.Sound::render(stack(memory), piece, reverb.data(), hit, kReverbAmountAdjust, false, kMaxSampleValue, nullptr);
		}
		per_plugin::own<AudioEngine::SideChainHitPending>() = 0;
		per_plugin::own<AudioEngine::AudioSampleTimer>() += uint32_t(piece.size());
	}
}

} // namespace deluq::board
