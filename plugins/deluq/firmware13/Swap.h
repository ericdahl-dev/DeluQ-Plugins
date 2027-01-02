// From one sound to the next on the audio thread.
#pragma once
#include "common/block_resampler.h"
#include "dsp/stereo_sample.h"
#include <algorithm>
#include <array>
#include <span>

namespace deluq {

/// The change from one sound to the next, on the audio thread, without a click: what sounds is faded out in 6 ms before its voices end,
/// and the notes that come meanwhile start on the next one. Only one synth ever plays. In silence the change is made at once.
class Swap {
public:
	using Midi = deluge::vst::BlockResampler::TimedMidiEvent;

	/// At the start of a block: whether the next sound has to wait.
	bool waits(bool isPending) {
		if (!isPending) {
			left_ = kNone;
		}
		else if (left_ == kNone && sounds_) {
			left_ = kLength;
		}
		return left_ != kNone;
	}
	/// Between two pieces: whether the old sound has gone.
	[[nodiscard]] bool isOver() const { return left_ == 0; }
	void end() {
		left_ = kNone;
		sounds_ = false;
	}
	/// Audio stops or starts: nothing fades, sounds or waits.
	void reset() {
		end();
		count_ = 0;
	}
	/// Whether the event is kept for the next sound. There is room for more than a player sends in 6 ms; past that notes that would start
	/// are lost, but never what ends one.
	bool keeps(Midi const& event) {
		if (left_ == kNone) {
			return false;
		}
		int const type = event.status & 0xF0;
		bool const isOn = type == 0x90 && event.data2 > 0, isOff = type == 0x80 || (type == 0x90 && event.data2 == 0);
		if (!isOn && !isOff) { // of one controller the last value counts, until a note comes between
			for (size_t i = count_; i > 0 && !isNote(kept_[i - 1]); i--) {
				if (isSameController(kept_[i - 1], event)) {
					remove(i - 1);
					break;
				}
			}
		}
		if (count_ < kept_.size() - kForEnds) {
			kept_[count_++] = event;
			return true;
		}
		// Full. The next sound has no other notes than those kept here, so a note goes with its end
		auto const drop = [&](auto const& which) {
			for (size_t i = count_; i > 0; i--) {
				if (which(kept_[i - 1])) {
					remove(i - 1);
				}
			}
		};
		if (isOff) {
			drop([&](Midi const& kept) { return isNote(kept) && kept.channel == event.channel && kept.data1 == event.data1; });
		}
		else if (type == 0xB0 && (event.data1 == 64 || event.data1 == 120 || event.data1 == 123)) { // the pedal and the two that end all
			if (event.data1 != 64) {
				drop([&](Midi const& kept) { return isNote(kept) && kept.channel == event.channel; });
			}
			drop([&](Midi const& kept) { return isSameController(kept, event); });
			kept_[count_++] = event; // one of each for each channel: kForEnds
		}
		return true;
	}
	template <typename Handle>
	void giveKept(Handle&& handle) {
		if (left_ != kNone) {
			return;
		}
		size_t const count = count_;
		count_ = 0;
		for (size_t i = 0; i < count; i++) {
			handle(kept_[i]);
		}
	}
	/// What the sound has rendered, before the reverb.
	void hear(std::span<StereoSample> audio, std::span<int32_t> reverb) {
		if (left_ == kNone) {
			sounds_ = false;
			for (StereoSample const& sample : audio) {
				sounds_ = sounds_ || std::abs(int64_t(sample.l)) > kSilence || std::abs(int64_t(sample.r)) > kSilence;
			}
			return;
		}
		for (size_t i = 0; i < audio.size(); i++) {
			left_ -= left_ > 0 ? 1 : 0;
			int64_t const straight = int64_t(left_) * 32768 / kLength;
			int64_t const gain = straight * straight * (3 * 32768 - 2 * straight) >> 30; // it starts and ends level
			audio[i].l = int32_t(audio[i].l * gain >> 15);
			audio[i].r = int32_t(audio[i].r * gain >> 15);
			reverb[i] = int32_t(reverb[i] * gain >> 15);
		}
	}

private:
	static constexpr int kNone = -1;
	static constexpr int kLength = 264; ///< samples at 44.1 kHz
	static constexpr int64_t kSilence = 1 << 10;
	static constexpr size_t kForEnds = 3 * 16;
	static bool isNote(Midi const& event) { return (event.status & 0xF0) == 0x90 || (event.status & 0xF0) == 0x80; }
	static bool isSameController(Midi const& a, Midi const& b) {
		int const type = a.status & 0xF0;
		return a.status == b.status && a.channel == b.channel && !isNote(a) && (type == 0xE0 || type == 0xD0 || a.data1 == b.data1);
	}
	void remove(size_t at) {
		std::copy(kept_.begin() + std::ptrdiff_t(at) + 1, kept_.begin() + std::ptrdiff_t(count_), kept_.begin() + std::ptrdiff_t(at));
		count_--;
	}

	int left_ = kNone;
	bool sounds_ = false;
	std::array<Midi, 1024> kept_{};
	size_t count_ = 0;
};

} // namespace deluq
