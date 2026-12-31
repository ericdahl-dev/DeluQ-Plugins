// The eight knobs that a host sees: DeluQ's only parameters (engine/hosted/README.md, "Numbers for a host", which rules).
//
// Which thread may do what: setValue() comes from any thread, the audio thread too, so it takes no lock and no memory. play() is the
// audio thread's. All else is for the other threads.
#pragma once
#include "hosted/numbered_values.h"
#include <array>
#include <atomic>
#include <cstdint>
#include <juce_audio_processors/juce_audio_processors.h>

class UnpatchedParamSet;
class ParamManager;

namespace deluq {

inline constexpr int kKnobs = hosted::Engine::kControls;

/// Who set a knob. For Put back, which offers what the player, the host or the set would lose, but not what a preset brings.
enum class Who : uint8_t { Nobody, Window, Host, Set, Preset };
using Whose = std::array<Who, kKnobs>;

/// The clock behind "within half a second", in milliseconds; tests have their own.
inline uint32_t (*clockMs)() = &juce::Time::getMillisecondCounter;

class Knob final : public juce::RangedAudioParameter {
public:
	/// What the audio thread reads, in one piece: the value, who set it, and of which sound it is.
	struct Word {
		float value = 0.5f;
		Who who = Who::Nobody;
		uint32_t sound = 0;
		[[nodiscard]] bool set() const { return who != Who::Nobody; }
	};
	/// The text of a value, which only the synth knows.
	class Texts {
	public:
		virtual ~Texts() = default;
		[[nodiscard]] virtual juce::String knobText(int knob, float value) const = 0;
	};

	Knob(int index, Texts const& texts);

	[[nodiscard]] Word word() const { return unpacked(word_.load(std::memory_order_acquire)); }
	/// Changes it for the window or a new sound, without telling the host.
	void put(float value, Who who);
	void put(float value, Who who, uint32_t sound);
	/// Another place for an unset knob; nothing if the host has set it meanwhile.
	void show(float value);
	/// Tells the host what the knob shows, if that isn't what it has, or whatever it has. Not under a lock: a host may do anything then.
	void tell(bool always = false);
	/// The host sent back an old value: it has to be told again.
	[[nodiscard]] bool wantsTelling() { return tellAgain_.exchange(false, std::memory_order_acq_rel); }
	/// The host has moved it within the last second.
	[[nodiscard]] bool movedByHost() const;
	/// The player's hand is on it. The gesture itself is the host's to hear, and so not under a lock either.
	void hold(bool on) { held_.store(on, std::memory_order_relaxed); }
	[[nodiscard]] bool held() const { return held_.load(std::memory_order_relaxed); }

	float getValue() const override { return word().value; }
	void setValue(float value) override;
	float getDefaultValue() const override { return 0.5f; }
	juce::String getText(float value, int longest) const override;
	/// The synths have no way from a text to a value, so one that is typed changes nothing.
	float getValueForText(juce::String const& /*text*/) const override { return getValue(); }
	juce::NormalisableRange<float> const& getNormalisableRange() const override { return range_; }

	static uint64_t packed(Word const& word);
	static Word unpacked(uint64_t bits);

private:
	Texts const& texts_;
	int const index_;
	juce::NormalisableRange<float> const range_{0.0f, 1.0f};
	std::atomic<uint64_t> word_;
	std::atomic<uint64_t> told_; ///< the last value the host was told, and the one before it
	std::atomic<float> hostHas_{0.5f}; ///< what the host knows: the last it was told, or gave itself
	std::atomic<uint32_t> toldAt_{0};
	std::atomic<bool> echoes_{false}; ///< one old value may still come back
	std::atomic<bool> tellAgain_{false};
	std::atomic<bool> held_{false};
	std::atomic<uint32_t> hostMovedAt_{0};
	std::atomic<bool> hostMoved_{false};
	static_assert(std::atomic<uint64_t>::is_always_lock_free);
};

class Knobs {
public:
	/// Gives the host its eight parameters; the plugin owns them.
	Knobs(juce::AudioProcessor& plugin, Knob::Texts const& texts);

	Knob& operator[](int knob) { return *knobs_[size_t(knob)]; }
	Knob const& operator[](int knob) const { return *knobs_[size_t(knob)]; }

	/// The audio thread, before it renders: the knobs of the sound that plays, as the Sound's eight params have them. A word of another
	/// sound waits.
	void play(uint64_t sound, UnpatchedParamSet& params) const;

	/// A sound was read: `positions` are its own hostedControl1 to 8, or Slot::kUnset, and `places` what each knob shows.
	using Positions = std::array<int32_t, kKnobs>;
	void loaded(uint64_t sound, Positions const& positions, std::array<float, kKnobs> const& places, Whose const& whose);
	/// Where each stands now, for a file or for the synth that is asked: exactly as it was read unless it has been moved.
	[[nodiscard]] Positions positions() const;
	/// Whether one differs from the sound as it was read.
	[[nodiscard]] bool changed() const;
	[[nodiscard]] Whose whose() const;

private:
	std::array<Knob*, kKnobs> knobs_{};
	std::array<std::atomic<int32_t>, kKnobs> read_{};
};

} // namespace deluq
