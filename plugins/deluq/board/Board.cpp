// The board's engine behind DeluqEngine.h, for tests: the second engine beside firmware13/. It plays a preset as the board does. What it
// doesn't do, and says so where it is asked:
// - write a set with one of the six synths: save() gives nothing. With a plain sound a set's state is the preset's text alone
// - the Deluge's own synths but for a plain sound (PlainSound.h), and that only after takeDelugeSounds(); samples, MPE
// - the grain and trio effects (refused too)
// - the reverb: what a sound sends to it is dropped
// - follow the host's song: an arpeggiator, LFO or delay that is synced has the tempo, but not the beat
// Of the six synths only the 303 is held to the board's samples (tests/board). The other five come with it and aren't checked by this.
#include "../DeluqEngine.h"
#include "../DeluqPresetList.h"
#include "../firmware13/Swap.h"
#include "Playing.h"
#include "common/block_resampler.h"
#include "common/preset_handoff.h"
#include "hosted/numbered_values.h"
#include "modulation/params/param_set.h"
#include <algorithm>
#include <bitset>
#include <limits>
#include <mutex>
#include <optional>

namespace deluq {
namespace {
using board::Playing;
using deluge::vst::BlockResampler;
namespace numbered = hosted::numbered;
namespace params = deluge::modulation::params;

class BoardEngine final : public Engine {
public:
	explicit BoardEngine(Controls const& controls) : controls_(controls) {}

	Read load(std::string_view text, Assets const&, std::string_view name, bool silent,
	          std::function<void(Loaded const&)> const& loaded) override {
		std::lock_guard const lock(mutex_);
		next_.reclaim();
		board::Refusal why;
		auto next = std::make_unique<Next>();
		std::string missing;
		next->playing = Playing::read(text, takesPlain_, why, missing);
		if (why != board::Refusal::None) {
			lastError_ = why == board::Refusal::NotHere  ? takesPlain_ ? "This build for tests hasn't this sound's " + missing : kNotOurs
			             : why == board::Refusal::Effect ? "This build for tests hasn't this preset's effect"
			                                             : "This isn't a preset that can be read";
			return why == board::Refusal::NotHere ? Read::NotOurs : Read::Damaged;
		}
		next->number = sounds_ = sounds_ >= kSounds ? 1 : sounds_ + 1;
		next->silent = silent;
		loaded(whatWasLoaded(*next));
		lastError_.clear();
		name_ = name;
		text_ = text;
		newest_ = next->playing.get(); // it lives until another is published and reclaim() frees it, both under this lock
		next_.publish(std::move(next));
		if (!isPrepared_) { // no audio thread
			change();
			next_.reclaim();
		}
		return Read::Ok;
	}

	bool open(void const* state, int size, std::string& text, Assets&) override {
		std::string_view const bytes(static_cast<char const*>(state), size_t(std::max(size, 0)));
		if (!bytes.starts_with('<')) {
			std::lock_guard const lock(mutex_);
			lastError_ = "This build for tests opens a preset's text only";
			return false;
		}
		text = bytes;
		return true;
	}
	std::string name() const override {
		std::lock_guard const lock(mutex_);
		return name_;
	}
	std::string lastError() const override {
		std::lock_guard const lock(mutex_);
		return lastError_;
	}

	int prepare(double rate, int frames) override {
		std::lock_guard const lock(mutex_);
		resampler_.prepare(BlockResampler::Mode::SynthOutputOnly, rate, std::max(1, frames));
		midi_.reserve(BlockResampler::kMidiQueueCapacity);
		swap_.reset();
		change();
		next_.reclaim();
		isPrepared_ = true;
		return resampler_.getLatencySamples();
	}
	void release() override {
		std::lock_guard const lock(mutex_);
		isPrepared_ = false;
		change();
		next_.reclaim();
		if (now_.playing != nullptr) {
			Playing::Use const use(*now_.playing);
			now_.playing->allSoundOff();
		}
		pedal_ = false;
		held_.reset();
		sustained_.reset();
		resampler_.reset();
		midi_.clear();
		swap_.reset();
	}
	int latency() const override { return resampler_.getLatencySamples(); }
	double tailSeconds() const override { return 4; } // a guess

	void midi(int at, uint8_t const* bytes, int size) override {
		BlockResampler::TimedMidiEvent const event{.sampleOffset = at,
		                                           .status = bytes[0],
		                                           .data1 = size >= 2 ? bytes[1] : uint8_t(0),
		                                           .data2 = size >= 3 ? bytes[2] : uint8_t(0),
		                                           .channel = uint8_t(bytes[0] & 0x0F)};
		if (BlockResampler::hasRoomFor(event, midi_.size())) {
			midi_.push_back(event);
		}
	}
	void tempo(juce::AudioPlayHead* host) override {
		if (host != nullptr) {
			if (auto const position = host->getPosition()) {
				if (auto const bpm = position->getBpm(); bpm.hasValue() && *bpm > 0) {
					beatsPerMinute_ = *bpm;
				}
			}
		}
	}
	void render(float* left, float* right, int frames) override {
		juce::ScopedNoDenormals const noDenormals;
		if (!swap_.waits(next_.hasPending())) { // what sounds is faded out first
			change();
		}
		startBlock();
		resampler_.process(nullptr, nullptr, left, right, frames, midi_,
		                   [](void* self, std::span<StereoSample const>, std::span<StereoSample> out,
		                      std::span<BlockResampler::TimedMidiEvent const> events) { static_cast<BoardEngine*>(self)->chunk(out, events); },
		                   this);
		midi_.clear();
	}

	void takeDelugeSounds() override {
		takesPlain_ = true;
		settings_ = board::settingTable();
	}
	std::span<Setting const> settings() const override { return settings_; }
	int32_t setting(int setting) const override {
		std::lock_guard const lock(mutex_);
		return isSetting(setting) ? newest_->setting(setting) : 0;
	}
	void set(int setting, int32_t value) override {
		std::lock_guard const lock(mutex_);
		if (isSetting(setting)) {
			int const choices = settings_[size_t(setting)].choices;
			newest_->turn(setting, choices == 0 ? value : std::clamp(value, 0, choices - 1));
		}
	}
	std::string settingText(int setting, int32_t value) const override {
		return setting >= 0 && setting < int(settings_.size()) ? board::settingText(setting, value) : std::string();
	}
	uint32_t settingsVersion() const override {
		std::lock_guard const lock(mutex_);
		return sounds_;
	}

	// Never from the sound that plays: its text is read again and written with what was turned
	std::string preset() override {
		std::string text;
		std::optional<std::array<int32_t, board::kSettings>> settings;
		{
			std::lock_guard const lock(mutex_);
			text = text_;
			if (newest_ != nullptr && newest_->isPlain()) {
				settings = newest_->settings();
			}
		}
		return settings ? written(text, *settings) : written(text, controls_.positions());
	}
	void save(juce::MemoryBlock& state, std::string_view) override {
		state.reset();
		bool plain;
		{
			std::lock_guard const lock(mutex_);
			plain = newest_ != nullptr && newest_->isPlain();
		}
		if (plain) {
			auto const text = preset();
			state.append(text.data(), text.size());
		}
	}
	/// Empty if it can't be read or written
	template <typename Values>
	static std::string written(std::string_view text, Values const& values) {
		try {
			board::Refusal why;
			std::string missing;
			auto const sound = Playing::read(text, true, why, missing);
			return sound != nullptr ? sound->write(values) : std::string();
		} catch (...) { // out of memory
			return {};
		}
	}

private:
	struct Next {
		std::unique_ptr<Playing> playing;
		uint32_t number = 0; ///< for the knobs
		bool silent = false;
		Next* nextRetired = nullptr;
	};

	bool isSetting(int setting) const {
		return newest_ != nullptr && newest_->isPlain() && setting >= 0 && setting < int(settings_.size());
	}

	static Loaded whatWasLoaded(Next& next) {
		Playing::Use const use(*next.playing);
		auto const& slot = next.playing->sound().hosted_;
		Loaded sound{.sound = next.number};
		if (!slot) {
			sound.positions.fill(kUnset);
			return sound;
		}
		sound.engine = slot.savedName();
		sound.synth = int(std::ranges::find(hosted::kEngines, slot.kind(), &hosted::EngineInfo::kind) - std::begin(hosted::kEngines));
		auto* const set = next.playing->values().getUnpatchedParamSet();
		for (int i = 0; i < kKnobs; i++) {
			sound.positions[size_t(i)] = set->params[params::UNPATCHED_HOSTED_1 + i].getCurrentValue();
		}
		char record[hosted::Slot::kMaxRecordText];
		if (slot.recordText(record) != 0) {
			sound.record = record;
		}
		return sound;
	}

	/// The next sound in place of this one, if there is one. The old goes back with it, to be freed on another thread.
	void change() {
		next_.applyPending([this](Next& next) {
			std::swap(now_.playing, next.playing);
			now_.number = next.number;
			now_.silent = next.silent;
		});
	}
	/// What may have changed since: the knobs, a plain sound's settings and the tempo
	void startBlock() {
		if (now_.playing == nullptr) {
			return;
		}
		Playing::Use const use(*now_.playing);
		now_.playing->tempo(beatsPerMinute_);
		if (!now_.playing->sound().hosted_) {
			now_.playing->takeTurns();
			return; // the knobs do nothing for it
		}
		auto& set = *now_.playing->values().getUnpatchedParamSet();
		for (int i = 0; i < kKnobs; i++) {
			auto const control = controls_.control(i);
			if (control.sound != now_.number) {
				continue;
			}
			auto& param = set.params[params::UNPATCHED_HOSTED_1 + i];
			int32_t const now = param.getCurrentValue();
			int32_t const wanted = !control.set ? kUnset
			                       : now == kUnset || numbered::hostValueOf(now) != control.value ? numbered::positionOf(control.value)
			                                                                                       : now;
			if (wanted != now) {
				param.setCurrentValueBasicForSetup(wanted);
			}
		}
	}

	/// 64 samples at 44.1 kHz, rendered in pieces that end at the events
	void chunk(std::span<StereoSample> out, std::span<BlockResampler::TimedMidiEvent const> events) {
		for (size_t from = 0; from < out.size();) {
			if (swap_.isOver()) {
				change();
				swap_.end();
				startBlock();
			}
			if (now_.playing == nullptr) {
				std::fill(out.begin(), out.end(), StereoSample{0, 0});
				return;
			}
			Playing::Use const use(*now_.playing);
			swap_.giveKept([&](BlockResampler::TimedMidiEvent const& event) { handle(event); });
			while (!events.empty() && size_t(events.front().sampleOffset) <= from) {
				handle(events.front());
				events = events.subspan(1);
			}
			size_t const to = events.empty() ? out.size() : std::min(out.size(), size_t(events.front().sampleOffset));
			auto const piece = out.subspan(from, to - from);
			now_.playing->render(piece);
			std::array<int32_t, BlockResampler::kInternalBlockSize> noReverb{};
			swap_.hear(piece, std::span(noReverb).first(piece.size()));
			for (auto& sample : piece) {
				sample = {loud(sample.l), loud(sample.r)};
			}
			from = to;
		}
	}
	/// As the board writes a track to a file (DeluQ's track_tap.cpp)
	static int32_t loud(int32_t sample) {
		using Limits = std::numeric_limits<int32_t>;
		return int32_t(std::clamp<int64_t>(int64_t(sample) * 16, Limits::min(), Limits::max()));
	}

	// The channels are one
	void handle(BlockResampler::TimedMidiEvent const& event) {
		int const type = event.status & 0xF0, note = event.data1 & 0x7F, value = event.data2 & 0x7F;
		auto& sound = *now_.playing;
		if (swap_.keeps(event) || (now_.silent && type == 0x90 && value > 0)) {
			return;
		}
		if (type == 0x90 && value > 0) {
			held_.set(size_t(note));
			if (sustained_.test(size_t(note))) {
				sustained_.reset(size_t(note));
				sound.noteOff(note);
			}
			sound.noteOn(note, value);
		}
		else if (type == 0x80 || type == 0x90) {
			held_.reset(size_t(note));
			if (pedal_) {
				sustained_.set(size_t(note));
			}
			else {
				sound.noteOff(note);
			}
		}
		else if (type == 0xE0) {
			sound.expression(((note | value << 7) - 8192) * (1 << 18), X_PITCH_BEND);
		}
		else if (type == 0xD0) {
			sound.expression(note << 24, Z_PRESSURE);
		}
		else if (type == 0xB0 && note == 1) {
			sound.expression(value << 24, Y_SLIDE_TIMBRE);
		}
		else if (type == 0xB0 && note == 64) {
			pedal_ = value >= 64;
			for (int key = 0; !pedal_ && key < 128; key++) {
				if (sustained_.test(size_t(key)) && !held_.test(size_t(key))) {
					sound.noteOff(key);
				}
			}
			if (!pedal_) {
				sustained_.reset();
			}
		}
		else if (type == 0xB0 && (note == 120 || note == 123)) {
			pedal_ = false;
			held_.reset();
			sustained_.reset();
			if (note == 120) {
				sound.allSoundOff();
			}
			else {
				sound.allNotesOff();
			}
		}
	}

	Controls const& controls_;
	mutable std::mutex mutex_; ///< for all but the audio thread
	std::string name_, text_, lastError_;
	uint32_t sounds_ = 0;
	std::vector<Setting> settings_; ///< written before the first load
	Playing* newest_ = nullptr;     ///< the sound that was loaded last, whether it plays yet or waits
	bool isPrepared_ = false, takesPlain_ = false;
	deluge::vst::PresetHandoff<Next> next_;

	// The audio thread's
	Next now_;
	BlockResampler resampler_;
	std::vector<BlockResampler::TimedMidiEvent> midi_;
	Swap swap_;
	double beatsPerMinute_ = 120;
	bool pedal_ = false;
	std::bitset<128> held_, sustained_;
};
} // namespace

std::unique_ptr<Engine> makeEngine(Controls const& controls) {
	return std::make_unique<BoardEngine>(controls);
}

std::string rewritten(std::string_view text) {
	board::Refusal why;
	std::string missing;
	auto const sound = Playing::read(text, false, why, missing);
	return sound != nullptr ? sound->write() : std::string();
}

} // namespace deluq
