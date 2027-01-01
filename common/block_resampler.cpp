#include "common/block_resampler.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace deluge::vst {

namespace {
constexpr double kRateMatchEpsilon = 1e-3;
} // namespace

BlockResampler::BlockResampler() = default;
BlockResampler::~BlockResampler() = default;

int64_t BlockResampler::scaleMidiOffsetToInternal(int hostOffset, double hostSampleRate) noexcept {
	if (hostSampleRate <= 0.0) {
		return static_cast<int64_t>(hostOffset);
	}
	const double scaled = static_cast<double>(hostOffset) * (kInternalSampleRate / hostSampleRate);
	return std::max<int64_t>(0, static_cast<int64_t>(std::llround(scaled)));
}

void BlockResampler::prepare(Mode mode, double hostSampleRate, int maxHostBlockSize) {
	mode_ = mode;
	hostSampleRate_ = (hostSampleRate > 1.0) ? hostSampleRate : kInternalSampleRate;
	maxHostBlockSize_ = std::max(1, maxHostBlockSize);
	needsResampling_ = std::abs(hostSampleRate_ - kInternalSampleRate) > kRateMatchEpsilon;

	inRingL_.assign(kRingCapacity, 0.0f);
	inRingR_.assign(kRingCapacity, 0.0f);
	outRingL_.assign(kRingCapacity, 0.0f);
	outRingR_.assign(kRingCapacity, 0.0f);

	scheduledMidi_.reserve(kMidiQueueCapacity);
	chunkMidiScratch_.reserve(kMidiQueueCapacity);
	sliceMidiScratch_.reserve(kMidiQueueCapacity);

	if (!needsResampling_) {
		reportedLatencySamples_ = kInternalBlockSize;
		upWarmupInternal_ = 0;
		downLatencyHost_ = 0;
	}
	else {
		// Maximum input chunk passed to the upsampler in one host callback:
		// enough 64-sample internal blocks to cover maxHostBlockSize at 44.1 kHz, plus headroom.
		const double ratioDown = kInternalSampleRate / hostSampleRate_;
		const int maxInternalNeeded = static_cast<int>(std::ceil(maxHostBlockSize_ * ratioDown)) + kInternalBlockSize * 2;
		maxUpChunkSamples_ = std::max(kInternalBlockSize * 4, ((maxInternalNeeded + kInternalBlockSize - 1) / kInternalBlockSize) * kInternalBlockSize);

		upsampler_.prepare(kInternalSampleRate, hostSampleRate_, maxUpChunkSamples_);

		downLatencyHost_ = 0;
		int maxDownChunk = 0;
		if (mode_ == Mode::FxStereoInOut) {
			maxDownChunk = std::max(maxHostBlockSize_, 256);
			downsampler_.prepare(hostSampleRate_, kInternalSampleRate, maxDownChunk);
			downLatencyHost_ = downsampler_.delayInInputSamples();
		}
		scratchL_.assign(static_cast<std::size_t>(std::max(maxUpChunkSamples_, maxDownChunk)), 0.0f);
		scratchR_.assign(scratchL_.size(), 0.0f);

		// Exact combined round-trip latency in host samples:
		// - FxStereoInOut: downsampler delay + quantized chunk alignment + upsampler delay
		// - SynthOutputOnly: upsampler is pre-primed with `upWarmupInternal_` zeros in reset()
		//   so latency is those zeros plus 1 internal 64-sample chunk, both in host samples.
		const int upInBeforeOut = upsampler_.delayInInputSamples();
		upWarmupInternal_ = upInBeforeOut;
		const int internalChunkHost =
		    static_cast<int>(std::ceil(static_cast<double>(kInternalBlockSize) * (hostSampleRate_ / kInternalSampleRate)));
		if (mode_ == Mode::FxStereoInOut && upsampler_.isShortSinc()) {
			// The longest wait for the downsampler, a full chunk and the upsampler, and their rounding
			reportedLatencySamples_ =
			    downLatencyHost_
			    + static_cast<int>(std::ceil((kInternalBlockSize + upInBeforeOut) * (hostSampleRate_ / kInternalSampleRate)))
			    + 1;
		}
		else if (mode_ == Mode::FxStereoInOut) {
			const int upQuantizedSamples = ((upInBeforeOut + kInternalBlockSize - 1) / kInternalBlockSize) * kInternalBlockSize;
			const int upDelayHost =
			    static_cast<int>(std::ceil(static_cast<double>(upQuantizedSamples) * (hostSampleRate_ / kInternalSampleRate)));
			reportedLatencySamples_ = downLatencyHost_ + upDelayHost + 2 * internalChunkHost;
		}
		else {
			reportedLatencySamples_ =
			    internalChunkHost
			    + static_cast<int>(std::lround(static_cast<double>(upWarmupInternal_) * (hostSampleRate_ / kInternalSampleRate)));
		}
	}

	reset();
}

void BlockResampler::reset() noexcept {
	std::fill(inRingL_.begin(), inRingL_.end(), 0.0f);
	std::fill(inRingR_.begin(), inRingR_.end(), 0.0f);
	std::fill(outRingL_.begin(), outRingL_.end(), 0.0f);
	std::fill(outRingR_.begin(), outRingR_.end(), 0.0f);

	inWritePos_ = 0;
	inReadPos_ = 0;
	inCount_ = 0;

	outWritePos_ = 0;
	outReadPos_ = 0;
	outCount_ = 0;

	if (!needsResampling_) {
		// Pre-fill 64 zero samples in the output ring so host block reads start immediately
		// with exact 64-sample latency alignment at 44.1 kHz.
		for (int i = 0; i < kInternalBlockSize; ++i) {
			pushOutputRing(0.0f, 0.0f);
		}
	}
	else {
		downsampler_.clear();
		upsampler_.clear();
		// Pre-fill FX output ring with reportedLatencySamples_ zeros so popOutputRing never underflows
		// while the downsampler -> 64-sample FIFO -> upsampler pipeline warms up.
		// In SynthOutputOnly mode, pre-feed upWarmupInternal_ silent samples into the upsampler (so audio
		// begins immediately without callback lookahead jitter) and pre-fill internalChunkHost zeros in outRing_
		// so internalSampleCursor_ stays aligned behind hostSampleCursor_.
		if (mode_ == Mode::FxStereoInOut) {
			for (int i = 0; i < reportedLatencySamples_; ++i) {
				pushOutputRing(0.0f, 0.0f);
			}
		}
		else {
			std::fill(scratchL_.begin(), scratchL_.end(), 0.0f);
			std::fill(scratchR_.begin(), scratchR_.end(), 0.0f);
			for (int rem = upWarmupInternal_; rem > 0;) {
				const int n = std::min(rem, maxUpChunkSamples_);
				upsampleToOutputRing(n);
				rem -= n;
			}
			const int internalChunkHost = static_cast<int>(
			    std::ceil(static_cast<double>(kInternalBlockSize) * (hostSampleRate_ / kInternalSampleRate)));
			for (int i = 0; i < internalChunkHost; ++i) {
				pushOutputRing(0.0f, 0.0f);
			}
		}
	}

	internalSampleCursor_ = 0;
	hostSampleCursor_ = 0;
	scheduledMidi_.clear();
	chunkMidiScratch_.clear();
	sliceMidiScratch_.clear();
}

void BlockResampler::pushInputRing(float l, float r) noexcept {
	if (inCount_ >= kRingCapacity) {
		inReadPos_ = (inReadPos_ + 1) & kRingMask;
		--inCount_;
	}
	inRingL_[inWritePos_] = l;
	inRingR_[inWritePos_] = r;
	inWritePos_ = (inWritePos_ + 1) & kRingMask;
	++inCount_;
}

void BlockResampler::pushOutputRing(float l, float r) noexcept {
	if (outCount_ >= kRingCapacity) {
		outReadPos_ = (outReadPos_ + 1) & kRingMask;
		--outCount_;
	}
	outRingL_[outWritePos_] = l;
	outRingR_[outWritePos_] = r;
	outWritePos_ = (outWritePos_ + 1) & kRingMask;
	++outCount_;
}

void BlockResampler::popOutputRing(float& l, float& r) noexcept {
	if (outCount_ == 0) {
		l = 0.0f;
		r = 0.0f;
		return;
	}
	l = outRingL_[outReadPos_];
	r = outRingR_[outReadPos_];
	outReadPos_ = (outReadPos_ + 1) & kRingMask;
	--outCount_;
}

void BlockResampler::upsampleToOutputRing(int numSamples) {
	const int numOut = upsampler_.process(scratchL_.data(), scratchR_.data(), numSamples);
	for (int i = 0; i < numOut; ++i) {
		pushOutputRing(upsampler_.left()[i], upsampler_.right()[i]);
	}
}

void BlockResampler::runInternalChunk(InternalChunkCallback callback, void* userData) {
	if (inCount_ >= kInternalBlockSize) {
		for (int i = 0; i < kInternalBlockSize; ++i) {
			if (mode_ == Mode::FxStereoInOut) {
				internalIn_[i].l = floatToQ31Clamped(inRingL_[inReadPos_]);
				internalIn_[i].r = floatToQ31Clamped(inRingR_[inReadPos_]);
			}
			else {
				internalIn_[i] = StereoSample{0, 0};
			}
			inReadPos_ = (inReadPos_ + 1) & kRingMask;
			--inCount_;
		}
	}
	else {
		std::fill(internalIn_.begin(), internalIn_.end(), StereoSample{0, 0});
	}

	std::fill(internalOut_.begin(), internalOut_.end(), StereoSample{0, 0});

	chunkMidiScratch_.clear();
	const int64_t chunkStart = internalSampleCursor_;
	const int64_t chunkEnd = chunkStart + kInternalBlockSize;

	std::size_t writeIdx = 0;
	for (std::size_t i = 0; i < scheduledMidi_.size(); ++i) {
		const auto& ev = scheduledMidi_[i];
		if (ev.internalSamplePos < chunkEnd) {
			if (chunkMidiScratch_.size() < static_cast<std::size_t>(kMidiQueueCapacity)) {
				TimedMidiEvent localEv = ev.event;
				const int64_t rel = std::clamp<int64_t>(ev.internalSamplePos - chunkStart, 0, kInternalBlockSize - 1);
				localEv.sampleOffset = static_cast<int32_t>(rel);
				chunkMidiScratch_.push_back(localEv);
			}
		}
		else {
			scheduledMidi_[writeIdx++] = ev;
		}
	}
	scheduledMidi_.resize(writeIdx);

	if (callback != nullptr) {
		callback(userData, std::span<const StereoSample>(internalIn_.data(), kInternalBlockSize),
		         std::span<StereoSample>(internalOut_.data(), kInternalBlockSize),
		         std::span<const TimedMidiEvent>(chunkMidiScratch_.data(), chunkMidiScratch_.size()));
	}

	internalSampleCursor_ = chunkEnd;
}

void BlockResampler::process(const float* inLeft, const float* inRight, float* outLeft, float* outRight,
                             int numHostSamples, std::span<const TimedMidiEvent> hostMidiEvents,
                             InternalChunkCallback callback, void* userData) {
	ScopedNoDenormalsGuard noDenormals;

	if (numHostSamples <= 0) {
		return;
	}

	// Slice host blocks exceeding maxHostBlockSize_ into sub-blocks <= maxHostBlockSize_
	// so scratch buffers and ring capacities never overflow or stall. A host may announce more than the rings
	// hold for an offline render, so stay well below that too.
	const int maxSlice = std::clamp(maxHostBlockSize_, 1, static_cast<int>(kRingCapacity / 4));
	if (numHostSamples > maxSlice) {
		int offset = 0;
		while (offset < numHostSamples) {
			const int sliceLen = std::min(maxSlice, numHostSamples - offset);
			sliceMidiScratch_.clear();
			for (const auto& ev : hostMidiEvents) {
				if (!hasRoomFor(ev, sliceMidiScratch_.size())) {
					continue;
				}
				const int clampedPos = std::clamp<int>(ev.sampleOffset, 0, numHostSamples - 1);
				if (clampedPos >= offset && clampedPos < offset + sliceLen) {
					TimedMidiEvent shifted = ev;
					shifted.sampleOffset = static_cast<int32_t>(clampedPos - offset);
					sliceMidiScratch_.push_back(shifted);
				}
			}
			const float* sliceInL = (inLeft != nullptr) ? (inLeft + offset) : nullptr;
			const float* sliceInR = (inRight != nullptr) ? (inRight + offset) : nullptr;
			float* sliceOutL = (outLeft != nullptr) ? (outLeft + offset) : nullptr;
			float* sliceOutR = (outRight != nullptr) ? (outRight + offset) : nullptr;
			const auto sliceMidi =
			    std::span<const TimedMidiEvent>(sliceMidiScratch_.data(), sliceMidiScratch_.size());
			if (!needsResampling_) {
				processAt44100(sliceInL, sliceInR, sliceOutL, sliceOutR, sliceLen, sliceMidi, callback, userData);
			}
			else {
				processResampled(sliceInL, sliceInR, sliceOutL, sliceOutR, sliceLen, sliceMidi, callback, userData);
			}
			sanitizeAndClampFloatBuffer(sliceOutL, sliceOutR, sliceLen);
			offset += sliceLen;
		}
		return;
	}

	if (!needsResampling_) {
		processAt44100(inLeft, inRight, outLeft, outRight, numHostSamples, hostMidiEvents, callback, userData);
	}
	else {
		processResampled(inLeft, inRight, outLeft, outRight, numHostSamples, hostMidiEvents, callback, userData);
	}

	sanitizeAndClampFloatBuffer(outLeft, outRight, numHostSamples);
}

void BlockResampler::processAt44100(const float* inLeft, const float* inRight, float* outLeft, float* outRight,
                                    int numHostSamples, std::span<const TimedMidiEvent> hostMidiEvents,
                                    InternalChunkCallback callback, void* userData) {
	// Schedule incoming MIDI relative to the exact internal stream position at the end of queued input.
	// At 44.1 kHz with 64-sample FIFO, sample offset in this host block corresponds to `inCount_ + hostOffset`
	// relative to the next internal chunk start `internalSampleCursor_`.
	const int64_t baseInternalPos = internalSampleCursor_ + static_cast<int64_t>(inCount_);
	for (const auto& ev : hostMidiEvents) {
		if (!hasRoomFor(ev, scheduledMidi_.size())) {
			continue;
		}
		const int32_t clampedOffset = std::clamp<int32_t>(ev.sampleOffset, 0, numHostSamples - 1);
		scheduledMidi_.push_back(ScheduledMidiEvent{
		    .internalSamplePos = baseInternalPos + clampedOffset,
		    .event = ev,
		});
	}

	for (int i = 0; i < numHostSamples; ++i) {
		const float inL = (mode_ == Mode::FxStereoInOut && inLeft != nullptr) ? inLeft[i] : 0.0f;
		const float inR = (mode_ == Mode::FxStereoInOut && inRight != nullptr) ? inRight[i] : 0.0f;
		pushInputRing(inL, inR);

		if (inCount_ >= kInternalBlockSize) {
			runInternalChunk(callback, userData);
			for (int k = 0; k < kInternalBlockSize; ++k) {
				pushOutputRing(q31ToFloatClamped(internalOut_[k].l), q31ToFloatClamped(internalOut_[k].r));
			}
		}

		float oL = 0.0f;
		float oR = 0.0f;
		popOutputRing(oL, oR);
		if (outLeft != nullptr) {
			outLeft[i] = oL;
		}
		if (outRight != nullptr) {
			outRight[i] = oR;
		}
	}
}

void BlockResampler::processResampled(const float* inLeft, const float* inRight, float* outLeft, float* outRight,
                                      int numHostSamples, std::span<const TimedMidiEvent> hostMidiEvents,
                                      InternalChunkCallback callback, void* userData) {
	if (mode_ == Mode::SynthOutputOnly) {
		// Upsampler warmup was absorbed in reset() and outRing_ starts with internalChunkHost zeros,
		// so internalSampleCursor_ * (hostSR / 44100) <= hostSampleCursor_ always holds and MIDI
		// timestamps map directly to round((hostSampleCursor_ + offset) * 44100 / hostSR).
		// Round the sum: rounding both parts would move a note by a sample depending on where the block starts.
		for (const auto& ev : hostMidiEvents) {
			if (!hasRoomFor(ev, scheduledMidi_.size())) {
				continue;
			}
			const int32_t clampedHostOffset = std::clamp<int32_t>(ev.sampleOffset, 0, numHostSamples - 1);
			scheduledMidi_.push_back(ScheduledMidiEvent{
			    .internalSamplePos = static_cast<int64_t>(
			        std::llround(static_cast<double>(hostSampleCursor_ + clampedHostOffset)
			                     * (kInternalSampleRate / hostSampleRate_))),
			    .event = ev,
			});
		}
	}
	else {
		const int64_t downLatencyInternal = scaleMidiOffsetToInternal(downLatencyHost_, hostSampleRate_);
		const int64_t baseInternalPos =
		    internalSampleCursor_ + static_cast<int64_t>(inCount_) + downLatencyInternal;
		for (const auto& ev : hostMidiEvents) {
			if (!hasRoomFor(ev, scheduledMidi_.size())) {
				continue;
			}
			const int32_t clampedHostOffset = std::clamp<int32_t>(ev.sampleOffset, 0, numHostSamples - 1);
			scheduledMidi_.push_back(ScheduledMidiEvent{
			    .internalSamplePos = baseInternalPos + scaleMidiOffsetToInternal(clampedHostOffset, hostSampleRate_),
			    .event = ev,
			});
		}
	}

	if (mode_ == Mode::FxStereoInOut) {
		// Step 1: Downsample host input in slices the downsampler can take
		int processed = 0;
		const int maxChunk = downsampler_.maxInputSamples();
		while (processed < numHostSamples) {
			const int n = std::min(maxChunk, numHostSamples - processed);
			for (int i = 0; i < n; ++i) {
				scratchL_[static_cast<std::size_t>(i)] = (inLeft != nullptr) ? inLeft[processed + i] : 0.0f;
				scratchR_[static_cast<std::size_t>(i)] = (inRight != nullptr) ? inRight[processed + i] : 0.0f;
			}
			const int outLen = downsampler_.process(scratchL_.data(), scratchR_.data(), n);
			for (int i = 0; i < outLen; ++i) {
				pushInputRing(downsampler_.left()[i], downsampler_.right()[i]);
			}
			processed += n;
		}
	}
	else {
		// Synth mode: pull 64-sample chunks from internalSampleCursor_ and upsample until outCount_ >= numHostSamples
		// (outRing_ starts pre-primed with internalChunkHost zeros after upsampler warmup was absorbed in reset()).
		const int64_t outTargetHost = static_cast<int64_t>(numHostSamples);
		while (static_cast<int>(outCount_) < outTargetHost) {
			const int maxChunks = std::max(1, maxUpChunkSamples_ / kInternalBlockSize);
			const int remainingHost = static_cast<int>(outTargetHost - static_cast<int64_t>(outCount_));
			const int estInternal = static_cast<int>(std::ceil(static_cast<double>(remainingHost) * (kInternalSampleRate / hostSampleRate_)));
			const int chunksToRun = std::clamp((estInternal + kInternalBlockSize - 1) / kInternalBlockSize, 1, maxChunks);

			const int totalIn = chunksToRun * kInternalBlockSize;
			for (int c = 0; c < chunksToRun; ++c) {
				runInternalChunk(callback, userData);
				const int base = c * kInternalBlockSize;
				for (int k = 0; k < kInternalBlockSize; ++k) {
					scratchL_[static_cast<std::size_t>(base + k)] = q31ToFloatClamped(internalOut_[k].l);
					scratchR_[static_cast<std::size_t>(base + k)] = q31ToFloatClamped(internalOut_[k].r);
				}
			}

			upsampleToOutputRing(totalIn);
		}

		for (int i = 0; i < numHostSamples; ++i) {
			float oL = 0.0f;
			float oR = 0.0f;
			popOutputRing(oL, oR);
			if (outLeft != nullptr) {
				outLeft[i] = oL;
			}
			if (outRight != nullptr) {
				outRight[i] = oR;
			}
		}
		hostSampleCursor_ += numHostSamples;
		return;
	}

	// FX mode: run as many 64-sample internal chunks as ready in input ring, then upsample produced blocks
	while (inCount_ >= kInternalBlockSize) {
		const int maxChunks = std::max(1, maxUpChunkSamples_ / kInternalBlockSize);
		const int availableChunks = static_cast<int>(inCount_ / kInternalBlockSize);
		const int chunksToRun = std::min(maxChunks, availableChunks);
		const int totalIn = chunksToRun * kInternalBlockSize;

		for (int c = 0; c < chunksToRun; ++c) {
			runInternalChunk(callback, userData);
			const int base = c * kInternalBlockSize;
			for (int k = 0; k < kInternalBlockSize; ++k) {
				scratchL_[static_cast<std::size_t>(base + k)] = q31ToFloatClamped(internalOut_[k].l);
				scratchR_[static_cast<std::size_t>(base + k)] = q31ToFloatClamped(internalOut_[k].r);
			}
		}

		upsampleToOutputRing(totalIn);
	}

	// Pre-fill FX output ring only up to what's needed; never pad if startup already ran
	// (Note: downsampler + upsampler startup zeros are already covered by reportedLatencySamples_).
	for (int i = 0; i < numHostSamples; ++i) {
		float oL = 0.0f;
		float oR = 0.0f;
		popOutputRing(oL, oR);
		if (outLeft != nullptr) {
			outLeft[i] = oL;
		}
		if (outRight != nullptr) {
			outRight[i] = oR;
		}
	}
}

} // namespace deluge::vst
