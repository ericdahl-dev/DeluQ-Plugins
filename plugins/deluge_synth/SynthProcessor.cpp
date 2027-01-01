#include "plugins/deluge_synth/SynthProcessor.h"
#if DELUQ_PLUGIN
#include "plugins/deluq/DeluqEditor.h"
#include "plugins/deluq/DeluqPresetList.h"
#else
#include "plugins/deluge_synth/SynthEditor.h"
#endif

#include "common/denormal_guard.h"
#include "dsp/dx/dx7note.h"
#include "host_shim/model_stack_storage.h"
#include "host_shim/vst_state_envelope.h"
#include "host_shim/xml_memory_io.h"
#include "model/model_stack.h"
#include "modulation/params/param_set.h"
#include "modulation/patch/patch_cable_set.h"
#include "storage/multi_range/multi_wave_table_range.h"
#include "storage/multi_range/multisample_range.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <sstream>

namespace deluge::vst {

namespace params = deluge::modulation::params;

namespace {

constexpr double kTicksPerBeat = 96.0;
constexpr double kTickEpsilon = 1e-4; // absorbs rounding in the accumulated beat position, far below one sample

#if !DELUQ_PLUGIN
/// DeluQ names its own engine on the sound's tag. Without that engine the preset would play as an unrelated FM sound.
bool isDeluqPreset(std::string_view xml) {
	for (const std::string_view tag : {"<sound", "<synth"}) {
		const auto start = xml.find(tag);
		if (start != std::string_view::npos
		    && xml.substr(start, xml.find('>', start) - start).find("hostedEngine=") != std::string_view::npos) {
			return true;
		}
	}
	return false;
}
#endif

std::string formatFirmwareBadge(const FirmwareVersion& fw) {
	const auto v = fw.version();
	std::ostringstream ss;
	if (fw.type() == FirmwareVersion::Type::COMMUNITY) {
		ss << 'c';
	}
	ss << static_cast<int>(v.major) << '.' << static_cast<int>(v.minor) << '.' << static_cast<int>(v.patch);
	return ss.str();
}

void swapSoundStateImpl(VstSound& src, VstSound& dst, ParamManagerForTimeline& srcPm,
                        ParamManagerForTimeline& dstPm, Song& dstSong,
                        std::unique_ptr<EmbeddedAudioBank>& liveAudioBank,
                        std::unique_ptr<EmbeddedAudioBank>& snapAudioBank) {
	dst.killAllVoices();
	dst.arpeggiator.reset();

	// Copy ModControllableAudio scalar settings WITHOUT copying Delay/ModFX/Grain backing slabs
	dst.lpfMode = src.lpfMode;
	dst.hpfMode = src.hpfMode;
	dst.filterRoute = src.filterRoute;
	dst.clippingAmount = src.clippingAmount;
	dst.bassFreq = src.bassFreq;
	dst.trebleFreq = src.trebleFreq;
	dst.sidechain.cloneFrom(&src.sidechain);
	dst.delay = src.delay;
	dst.delay.discardBuffers();
	dst.stutterConfig = src.stutterConfig;
	dst.stutterConfig.useSongStutter = false;
	dst.compressor.setup(src.compressor.getAttack(), src.compressor.getRelease(), src.compressor.getThreshold(),
	                     src.compressor.getRatio(), src.compressor.getSidechain(), src.compressor.getBlend(), 1.35f);
	dst.compressor.reset();
	dst.setModFXType(src.modFXType_);
	dst.clearModFXState();

	// Copy Sound-specific attributes
	dst.polyphonic = src.polyphonic;
	dst.maxVoiceCount = src.maxVoiceCount;
	dst.transpose = src.transpose;
	dst.cents = src.cents;
	dst.numUnison = src.numUnison;
	dst.unisonDetune = src.unisonDetune;
	dst.unisonStereoSpread = src.unisonStereoSpread;
	dst.synthMode = src.synthMode;
	dst.hosted_.swapWith(src.hosted_); // DeluQ: the old engine is freed with the retired snapshot, off the audio thread
	dst.modulator1ToModulator0 = src.modulator1ToModulator0;
	dst.sideChainSendLevel = src.sideChainSendLevel;
	dst.oscillatorSync = src.oscillatorSync;
	dst.voicePriority = src.voicePriority;
	dst.oscRetriggerPhase = src.oscRetriggerPhase;
	dst.modulatorRetriggerPhase = src.modulatorRetriggerPhase;
	for (int m = 0; m < kNumModulators; ++m) {
		dst.modulatorTranspose[m] = src.modulatorTranspose[m];
		dst.modulatorCents[m] = src.modulatorCents[m];
	}
	for (int i = 0; i < LFO_COUNT; ++i) {
		dst.lfoConfig[i] = src.lfoConfig[i];
	}
	for (int k = 0; k < kNumModButtons; ++k) {
		for (int w = 0; w < kNumPhysicalModKnobs; ++w) {
			dst.modKnobs[k][w] = src.modKnobs[k][w];
		}
	}
	dst.arpSettings.cloneFrom(&src.arpSettings);
	dst.arpSettings.notePattern = src.arpSettings.notePattern; // cloneFrom() leaves it out

	// Swap Sources metadata, MultiRangeArray buffers, and DX7 patches O(1) without RT alloc/dealloc.
	for (int s = 0; s < kNumSources; ++s) {
		Source& ss = src.sources[s];
		Source& ds = dst.sources[s];
		ds.oscType = ss.oscType;
		ds.sampleControls = ss.sampleControls;
		ds.transpose = ss.transpose;
		ds.cents = ss.cents;
		ds.repeatMode = ss.repeatMode;
		ds.timeStretchAmount = ss.timeStretchAmount;
		ds.defaultRangeI = ss.defaultRangeI;
		ds.ranges.swapStateWith(&ss.ranges);
		std::swap(ds.ranges.elementSize, ss.ranges.elementSize);
		std::swap(ds.dxPatch, ss.dxPatch);
		ds.dxPatchChanged = false;
		ss.dxPatchChanged = false;
	}

	// Swap decoded Sample/WaveTable ownership O(1) so old bank retires inside snap for off-thread destruction.
	std::swap(liveAudioBank, snapAudioBank);

	// Swap ParamManager collections O(1) so old collections retire inside srcPm for off-thread destruction.
	dstPm.swapParamCollectionsWith(&srcPm);
	dstPm.getUnpatchedParamSet()->kind = params::Kind::UNPATCHED_SOUND;

	// Re-run doneReadingFromFile and full post-load patching on live dst
	dst.doneReadingFromFile();
	dst.globalSourceValues.fill(0);
	dst.sourcesChanged = 0;
	dst.monophonicExpressionValues.fill(0);
	dst.expressionSourcesChangedAtSynthLevel.reset();

	ModelStackStorage msStorage;
	auto* ms = setupModelStackWithThreeMainThingsButNoNoteRow(msStorage.raw(), &dstSong, &dst, nullptr, &dstPm);
	auto* patchCableSet = dstPm.getPatchCableSet();
	auto* msPatch = ms->addParamCollectionAndId(patchCableSet, dstPm.getPatchCableSetSummary(), 0);
	patchCableSet->setupPatching(msPatch);
	dst.patcher.performInitialPatching(dst, dstPm);
	dst.reassessRenderSkippingStatus(ms->addSoundFlags());
}

} // namespace

ParsedPatchState::~ParsedPatchState() {
	if (scratchCtx && sound) {
		ScopedEngineContext scope(*scratchCtx);
		sound->killAllVoices();
		sound.reset();
	}
}

SynthProcessor::SynthProcessor()
    : AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true)),
#if DELUQ_PLUGIN // DeluQ: a host sees its eight knobs and no others
      deluq_(*this), apvts_(deluq_.inside, nullptr, "DelugeSynthParams", SynthParamBridge::createParameterLayout()) {
#else
      apvts_(*this, nullptr, "DelugeSynthParams", SynthParamBridge::createParameterLayout()) {
#endif
	initImmutableTablesOnce();
	paramBridge_.bind(apvts_);

	ctx_ = std::make_unique<EngineContext>();
	ctx_->reverb.setModel(deluge::dsp::Reverb::Model::MUTABLE);
	ctx_->reverb.setRoomSize(0.6f);
	ctx_->reverb.setDamping(0.72f);
	ctx_->reverb.setWidth(1.0f);
	ctx_->reverb.setHPF(0.0f);
	ctx_->reverb.setLPF(1.0f);

	{
		ScopedEngineContext scope(*ctx_);
		sound_ = std::make_unique<VstSound>();
		initializeDefaultPatchOnAudioState();
	}

	midiScratch_.reserve(BlockResampler::kMidiQueueCapacity);
	resampler_.prepare(BlockResampler::Mode::SynthOutputOnly, 44100.0, 512);
	setLatencySamples(resampler_.getLatencySamples());
	updateTailLengthEstimate();
#if DELUQ_PLUGIN
	deluq_.model.choosePreset(deluq::firstOf(0));
#endif
}

SynthProcessor::~SynthProcessor() {
	cancelPendingUpdate();
	stopTimer();
	presetHandoff_.clear();
	patchCableBridge_.drainRetiredNodes();
	if (ctx_ && sound_) {
		ScopedEngineContext scope(*ctx_);
		sound_->killAllVoices();
		sound_.reset();
	}
	liveAudioBank_.reset();
}

void SynthProcessor::initializeDefaultPatchOnAudioState() {
	if (paramManager_.setupWithPatching() != Error::NONE) {
		return;
	}
	VstSound::initParams(&paramManager_);
	sound_->setupAsDefaultSynth(&paramManager_);
	sound_->arpSettings.mode = ArpMode::OFF;
	sound_->stutterConfig.useSongStutter = false;
	paramManager_.ensureExpressionParamSetExists();

	ModelStackStorage msStorage;
	auto* ms = setupModelStackWithThreeMainThingsButNoNoteRow(msStorage.raw(), &ctx_->firmwareSong(), sound_.get(),
	                                                          nullptr,
	                                                          &paramManager_);
	auto* pcs = paramManager_.getPatchCableSet();
	pcs->setupPatching(ms->addParamCollectionAndId(pcs, paramManager_.getPatchCableSetSummary(), 0));
	sound_->patcher.performInitialPatching(*sound_, paramManager_);
	sound_->reassessRenderSkippingStatus(ms->addSoundFlags());

	paramBridge_.snapshotFromEngine(*sound_, paramManager_, *ctx_, mpeEnabled_, outputTrimDb_, arpBypass_,
	                                stutterTrigger_);
	paramBridge_.syncSnapshotToApvtsOnMessageThread(apvts_);
	cachedPatchXml_ = MemoryXMLSerializer::serializeSoundPatch(*sound_, paramManager_, *ctx_);
	cachedPatchName_ = "Init Default Synth";
	cachedFirmwareBadge_ = "c1.3.0";
	cachedWarnings_.clear();
	liveNotePattern_ = sound_->arpSettings.notePattern;
	for (std::size_t i = 0; i < PATTERN_MAX_BUFFER_SIZE; ++i) {
		pendingNotePattern_[i].store(liveNotePattern_[i], std::memory_order_relaxed);
	}
	notePatternModified_ = false;
	notePatternPendingSeq_.store(0u, std::memory_order_relaxed);
	appliedNotePatternSeq_ = 0u;
	livePresetGen_ = 1u;
	nonRtPresetGen_.store(1u, std::memory_order_release);
	appliedCommandSeq_ = 0u;
	hasLocalPatchCableEdits_ = false;
	cachedBaseCableSnap_ = PatchCableSnapshot{};
	{
		const uint8_t count = std::min<uint8_t>(pcs->numPatchCables, static_cast<uint8_t>(kMaxNumPatchCables));
		const uint8_t usableCount = std::min<uint8_t>(pcs->numUsablePatchCables, count);
		cachedBaseCableSnap_.numCables = count;
		cachedBaseCableSnap_.numUsable = usableCount;
		cachedBaseCableSnap_.presetGen = 1u;
		for (uint8_t i = 0; i < count; ++i) {
			cachedBaseCableSnap_.cables[i].source = pcs->patchCables[i].from;
			cachedBaseCableSnap_.cables[i].destinationDescriptor =
			    pcs->patchCables[i].destinationParamDescriptor.data;
			cachedBaseCableSnap_.cables[i].polarity = pcs->patchCables[i].polarity;
			cachedBaseCableSnap_.cables[i].amountQ31 = pcs->patchCables[i].param.currentValue;
			cachedBaseCableSnap_.cables[i].usable = (i < usableCount);
		}
	}
	patchCableBridge_.publishSnapshot(paramManager_, livePresetGen_, appliedCommandSeq_, hasLocalPatchCableEdits_);
	publishDx7TelemetryFromSound();
	updateTelemetryAtomics();
	currentSynthMode_.store(static_cast<int>(sound_->synthMode), std::memory_order_relaxed);
}

void SynthProcessor::prepareToPlay(double sampleRate, int samplesPerBlock) {
	std::unique_lock<std::mutex> stateLock(nonRtStateMutex_);
	const int maxBlock = std::max(1, samplesPerBlock);
	resampler_.prepare(BlockResampler::Mode::SynthOutputOnly, sampleRate, maxBlock);
	const int latency = resampler_.getLatencySamples();
	midiScratch_.reserve(BlockResampler::kMidiQueueCapacity);

	{
		ScopedEngineContext scope(*ctx_);
		sound_->prepare();
#if DELUQ_PLUGIN
		deluq_.swap.reset();
#endif
		ctx_->stutterer.prepare();
		applyPendingPresetOnAudioThread();
		const uint32_t patSeq = notePatternPendingSeq_.load(std::memory_order_acquire);
		if (patSeq != appliedNotePatternSeq_) {
			for (std::size_t i = 0; i < PATTERN_MAX_BUFFER_SIZE; ++i) {
				sound_->arpSettings.notePattern[i] = pendingNotePattern_[i].load(std::memory_order_relaxed);
			}
			appliedNotePatternSeq_ = patSeq;
		}
		applyPendingDx7EditsOnAudioThread();
		(void)drainPendingModCommandsOnAudioThread();
		publishDx7TelemetryFromSound();
		updateTelemetryAtomics();
	}
	drainRetiredSnapshots();

	isPrepared_.store(true, std::memory_order_release);
	scheduleSyncPollOnMessageThread(); // the audio thread can't ask for it: posting a message may block

	// Last, and without the lock: this tells the host, which may save or stop the plugin before it returns
	stateLock.unlock();
	setLatencySamples(latency);
}

void SynthProcessor::releaseResources() {
	std::lock_guard<std::mutex> stateLock(nonRtStateMutex_);
	isPrepared_.store(false, std::memory_order_release);
	if (ctx_ && sound_) {
		ScopedEngineContext scope(*ctx_);
		// Apply a waiting preset before draining cable commands: edits made since it was loaded carry its generation and
		// would be discarded otherwise. This also means nothing is ever pending while unprepared.
		applyPendingPresetOnAudioThread();
		sound_->killAllVoices();
		sound_->arpeggiator.reset();
		drainPendingModCommandsOnAudioThread();
		applyPendingDx7EditsOnAudioThread();
		publishDx7TelemetryFromSound();
		updateTelemetryAtomics();
	}
	for (auto& b : sustainedNotes_) {
		b.reset();
	}
	for (auto& b : heldPhysicalNotes_) {
		b.reset();
	}
	sustainPedalDown_.fill(false);
	wasTransportPlaying_ = false;
	lastArpSyncTick_ = -1;
	chunkPpqAccumulator_ = 0.0;
	hasConsumedSideChainHit_ = false;
	lastConsumedSideChainHitTime_ = 0;
	resampler_.reset();
	midiScratch_.clear();
#if DELUQ_PLUGIN
	deluq_.swap.reset();
#endif
	drainRetiredSnapshots();
}

bool SynthProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const {
	const auto& out = layouts.getMainOutputChannelSet();
	return out == juce::AudioChannelSet::stereo();
}

// Converts JUCE's MidiBuffer into the pre-reserved list of TimedMidiEvent, without allocating
void SynthProcessor::takeMidi(const juce::MidiBuffer& midiMessages) {
	for (const auto meta : midiMessages) {
		const auto* raw = meta.data; // meta.getMessage() would copy, and allocate for a long SysEx
		const int rawSize = meta.numBytes;
		if (rawSize <= 0) {
			continue;
		}
		const uint8_t statusByte = raw[0];
		if (statusByte >= 0xF0u) {
			continue; // Ignore SysEx / system real-time on MIDI input
		}
		BlockResampler::TimedMidiEvent ev;
		ev.sampleOffset = meta.samplePosition;
		ev.status = statusByte;
		ev.channel = static_cast<uint8_t>(statusByte & 0x0Fu);
		ev.data1 = (rawSize >= 2) ? raw[1] : 0u;
		ev.data2 = (rawSize >= 3) ? raw[2] : 0u;
		if (BlockResampler::hasRoomFor(ev, midiScratch_.size())) {
			midiScratch_.push_back(ev);
		}
	}
}

// JUCE's own version drops the MIDI, and a key that is let go meanwhile would sound on afterwards
void SynthProcessor::processBlockBypassed(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages) {
	processBlock(buffer, midiMessages);
	buffer.clear();
}

void SynthProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages) {
	ScopedNoDenormalsGuard noDenormals;

	const int numSamples = buffer.getNumSamples();
	const int totalCh = buffer.getNumChannels();
	for (int ch = 2; ch < totalCh; ++ch) {
		buffer.clear(ch, 0, numSamples);
	}
	if (totalCh < 2) {
		return;
	}
	takeMidi(midiMessages);
	if (numSamples <= 0) {
		return; // its MIDI waits for the next block, behind what the resampler still holds
	}

	// Update transport sync
	TransportSync::syncFromPlayHead(getPlayHead(), ctx_->transport);
	if (TransportSync::resyncChunkPosition(ctx_->transport, chunkPpqAccumulator_, wasTransportPlaying_)) {
		lastArpSyncTick_ = -1;
	}

	float* outL = buffer.getWritePointer(0);
	float* outR = buffer.getWritePointer(1);

	{
		ScopedEngineContext scope(*ctx_);

		// Lock-free pending preset swap on audio thread
#if DELUQ_PLUGIN // DeluQ: what sounds is faded out first
		if (!deluq_.swap.waits(presetHandoff_.hasPending()))
#endif
		applyPendingPresetOnAudioThread();
#if DELUQ_PLUGIN
		deluq_.knobs.play(livePresetGen_, *paramManager_.getUnpatchedParamSet());
#endif
		// Apply any pending notePattern update from UI/state atomically (wait-free).
		const uint32_t patSeq = notePatternPendingSeq_.load(std::memory_order_acquire);
		if (patSeq != appliedNotePatternSeq_) {
			for (std::size_t i = 0; i < PATTERN_MAX_BUFFER_SIZE; ++i) {
				sound_->arpSettings.notePattern[i] = pendingNotePattern_[i].load(std::memory_order_relaxed);
			}
			sound_->rearrangeArpPattern();
			appliedNotePatternSeq_ = patSeq;
		}
		applyPendingDx7EditsOnAudioThread();

		// Apply dirty APVTS parameters (preserving XML q31_t for untouched params)
		bool patchingInvalidated = false;
		paramBridge_.applyDirtyParamsToEngine(*sound_, paramManager_, *ctx_, mpeEnabled_, outputTrimDb_,
		                                      arpBypass_, stutterTrigger_, patchingInvalidated);
		// Drain lock-free modulation matrix commands from UI (and republish snapshot if patching changed)
		const uint8_t prevUsable = paramManager_.getPatchCableSet()->numUsablePatchCables;
		const bool drainedPublished = drainPendingModCommandsOnAudioThread();
		if (patchingInvalidated) {
			ModelStackStorage msPatchStorage;
			auto* msBase = setupModelStackWithThreeMainThingsButNoNoteRow(msPatchStorage.raw(), &ctx_->firmwareSong(),
			                                                              sound_.get(), nullptr, &paramManager_);
			auto* pcs = paramManager_.getPatchCableSet();
			pcs->setupPatching(msBase->addParamCollectionAndId(pcs, paramManager_.getPatchCableSetSummary(), 0));
			sound_->patcher.performInitialPatching(*sound_, paramManager_);
			sound_->reassessRenderSkippingStatus(msBase->addSoundFlags());
			patchCableBridge_.publishSnapshot(paramManager_, livePresetGen_, appliedCommandSeq_,
			                                  hasLocalPatchCableEdits_);
		}
		else if (!drainedPublished && paramManager_.getPatchCableSet()->numUsablePatchCables != prevUsable) {
			patchCableBridge_.publishSnapshot(paramManager_, livePresetGen_, appliedCommandSeq_,
			                                  hasLocalPatchCableEdits_);
		}

		resampler_.process(nullptr, nullptr, outL, outR, numSamples,
		                   std::span<const BlockResampler::TimedMidiEvent>(midiScratch_.data(), midiScratch_.size()),
		                   &SynthProcessor::internalChunkCallback, this);

		updateTelemetryAtomics();
		publishDx7TelemetryFromSound();
		updateTailLengthEstimate();

	}
	midiScratch_.clear();

	// Compute stereo peak for UI meters
	float peakL = 0.0f;
	float peakR = 0.0f;
	for (int i = 0; i < numSamples; ++i) {
		peakL = std::max(peakL, std::abs(outL[i]));
		peakR = std::max(peakR, std::abs(outR[i]));
	}
	outLevelL_.store(peakL, std::memory_order_relaxed);
	outLevelR_.store(peakR, std::memory_order_relaxed);
}

void SynthProcessor::internalChunkCallback(void* userData, std::span<const StereoSample> /*inAudio*/,
                                           std::span<StereoSample> outAudio,
                                           std::span<const BlockResampler::TimedMidiEvent> chunkEvents) {
	auto* self = static_cast<SynthProcessor*>(userData);
	// Render the chunk in pieces, cut at each MIDI event and at each song tick a synced arpeggiator can step on, so both
	// take effect on their own sample. The firmware cuts its renders at ticks in the same way.
	std::size_t from = 0;
	while (from < outAudio.size()) {
#if DELUQ_PLUGIN
		if (self->deluq_.swap.isOver()) {
			self->applyPendingPresetOnAudioThread();
			self->deluq_.swap.end();
			self->deluq_.knobs.play(self->livePresetGen_, *self->paramManager_.getUnpatchedParamSet());
		}
#endif
		std::size_t due = 0;
		while (due < chunkEvents.size() && static_cast<std::size_t>(chunkEvents[due].sampleOffset) <= from) {
			++due;
		}
		const auto dueEvents = chunkEvents.first(due);
		chunkEvents = chunkEvents.subspan(due);
		std::size_t to = outAudio.size();
		if (!chunkEvents.empty()) {
			to = std::min(to, static_cast<std::size_t>(chunkEvents.front().sampleOffset));
		}
		if (self->isArpSyncedToTransport()) {
			to = std::min(to, from + self->samplesToNextTick());
		}
		self->processInternalChunk(outAudio.subspan(from, to - from), dueEvents);
		from = to;
	}
}

bool SynthProcessor::isArpSyncedToTransport() const noexcept {
	return ctx_->transport.isPlaying && !arpBypass_ && sound_->arpSettings.mode != ArpMode::OFF
	       && sound_->arpSettings.syncLevel != SYNC_LEVEL_NONE;
}

std::size_t SynthProcessor::samplesToNextTick() const noexcept {
	const double ticks = chunkPpqAccumulator_ * kTicksPerBeat;
	const double ticksLeft = std::floor(ticks + kTickEpsilon) + 1.0 - ticks;
	const double samplesPerTick = BlockResampler::kInternalSampleRate * 60.0 / (ctx_->transport.bpm * kTicksPerBeat);
	return static_cast<std::size_t>(std::clamp(std::ceil(ticksLeft * samplesPerTick - 1e-3), 1.0,
	                                           static_cast<double>(BlockResampler::kInternalBlockSize)));
}

void SynthProcessor::processInternalChunk(std::span<StereoSample> outAudio,
                                          std::span<const BlockResampler::TimedMidiEvent> chunkEvents) {
	ModelStackStorage msStorage;
	auto* ms = setupModelStackWithThreeMainThingsButNoNoteRow(msStorage.raw(), &ctx_->firmwareSong(), sound_.get(),
	                                                          nullptr,
	                                                          &paramManager_);

	// Respect Arp Bypass toggle without clobbering arpSettings.mode when bypassed
	const ArpMode savedArpMode = sound_->arpSettings.mode;
	if (arpBypass_ && savedArpMode != ArpMode::OFF) {
		sound_->arpSettings.mode = ArpMode::OFF;
	}

#if DELUQ_PLUGIN
	deluq_.swap.giveKept([&](const BlockResampler::TimedMidiEvent& ev) { handleMidiEvent(ev, ms); });
#endif
	for (const auto& ev : chunkEvents) {
		handleMidiEvent(ev, ms);
	}

	// 1. Zero per-instance rendering and reverb buffers
	const std::size_t n = outAudio.size();
	std::fill_n(ctx_->renderingMemory.begin(), n, StereoSample{0, 0});
	std::fill_n(ctx_->reverbMemory.begin(), n, 0);

	// 1b. Advance synced arpeggiator across internal 96-PPQN ticks covered by this chunk
	const double chunkEndPpq =
	    ctx_->transport.isPlaying
	        ? (chunkPpqAccumulator_
	           + (static_cast<double>(n) / BlockResampler::kInternalSampleRate) * (ctx_->transport.bpm / 60.0))
	        : chunkPpqAccumulator_;
	if (ctx_->transport.isPlaying && sound_->arpSettings.mode != ArpMode::OFF
	    && sound_->arpSettings.syncLevel != SYNC_LEVEL_NONE) {
		const int64_t tickNow = static_cast<int64_t>(chunkPpqAccumulator_ * kTicksPerBeat + kTickEpsilon);
		const int64_t nextChunkTick = static_cast<int64_t>(chunkEndPpq * kTicksPerBeat + kTickEpsilon);
		// Include tickNow when we haven't processed it yet (or jumped), and every new integer tick up to nextChunkTick - 1
		// (or at least tickNow itself if the chunk stays inside the same fractional tick).
		const int64_t startTick = (lastArpSyncTick_ < 0 || tickNow != lastArpSyncTick_) ? tickNow : (lastArpSyncTick_ + 1);
		const int64_t endTick = std::max(tickNow, nextChunkTick - 1);
		bool anyTickRan = false;
		for (int64_t tick = startTick; tick <= endTick; ++tick) {
			if (sound_->arpeggiator.hasAnyInputNotesActive()) {
				sound_->doTickForwardForArp(ms, static_cast<uint32_t>(tick));
				anyTickRan = true;
			}
			lastArpSyncTick_ = tick;
		}
		if (anyTickRan) {
			sound_->reassessRenderSkippingStatus(ms->addSoundFlags());
		}
	}
	else {
		lastArpSyncTick_ = -1;
	}

	// 2. Render Sound
	int32_t sideChainHitPending = 0;
	if (sound_->sideChainSendLevel > 0) {
		// The notes make the hits. The sidechain's sync only sets how fast it moves (see SideChain::getActualReleaseRate())
		if (ctx_->sizeLastSideChainHit != 0
		    && (!hasConsumedSideChainHit_ || ctx_->timeLastSideChainHit != lastConsumedSideChainHitTime_)) {
			sideChainHitPending = ctx_->sizeLastSideChainHit;
			lastConsumedSideChainHitTime_ = ctx_->timeLastSideChainHit;
			hasConsumedSideChainHit_ = true;
		}
	}

	auto renderSpan = std::span<StereoSample>(ctx_->renderingMemory.data(), n);
	// The engine keeps a new voice silent for its first render, to spread the CPU load on the hardware. That would delay
	// every note by one piece, so mark the voices started above as already past it.
	for (const auto& voice : sound_->voices()) {
		voice->justCreated = true;
	}
	// Song::renderAudio() sends each track to the reverb at half the level of its dry sound (volumePostFX >> 1)
	constexpr int32_t kReverbAmountAdjust = (1 << 27) >> 1;
	sound_->render(ms, renderSpan, ctx_->reverbMemory.data(), sideChainHitPending, kReverbAmountAdjust);
#if DELUQ_PLUGIN
	deluq_.swap.hear(renderSpan, std::span<int32_t>(ctx_->reverbMemory.data(), n));
#endif

	// 3. Explicit post-Sound::render Reverb step (§2.6)
	const int32_t reverbOutputVolume = renderReverbSidechain(sideChainHitPending, n);
	int32_t revAmpL = reverbOutputVolume;
	int32_t revAmpR = reverbOutputVolume;
	if (ctx_->reverbPan != 0) {
		int32_t panL = 0;
		int32_t panR = 0;
		if (shouldDoPanning(ctx_->reverbPan, &panL, &panR)) {
			revAmpL = multiply_32x32_rshift32(panL, revAmpL) << 2;
			revAmpR = multiply_32x32_rshift32(panR, revAmpR) << 2;
		}
	}
	ctx_->reverb.setPanLevels(revAmpL, revAmpR);
	ctx_->reverb.process(std::span<int32_t>(ctx_->reverbMemory.data(), n), renderSpan);
	if (ctx_->transport.isPlaying) {
		chunkPpqAccumulator_ = chunkEndPpq;
	}
	ctx_->audioSampleTimer += static_cast<uint32_t>(n);

	// Restore arp mode if bypassed
	if (arpBypass_ && savedArpMode != ArpMode::OFF) {
		sound_->arpSettings.mode = savedArpMode;
	}

	// 4. Output headroom scaling + trim -> outAudio (BlockResampler handles q31->float clamp)
	const double trimGain = (std::abs(outputTrimDb_) <= 0.01f)
	                            ? 1.0
	                            : std::pow(10.0, static_cast<double>(outputTrimDb_) / 20.0);
	const double totalGain = kDelugeSynthOutputScale * trimGain;
	for (std::size_t i = 0; i < n; ++i) {
		const double l = std::clamp(static_cast<double>(renderSpan[i].l) * totalGain, -2147483648.0, 2147483647.0);
		const double r = std::clamp(static_cast<double>(renderSpan[i].r) * totalGain, -2147483648.0, 2147483647.0);
		outAudio[i].l = static_cast<int32_t>(std::llround(l));
		outAudio[i].r = static_cast<int32_t>(std::llround(r));
	}
}

int32_t SynthProcessor::renderReverbSidechain(int32_t sideChainHitPending, std::size_t numSamples) {
	// What the firmware's updateReverbParams() and renderReverb() do with the reverb's sidechain on "auto": the reverb
	// follows the sound that sends the most to it, which here is the only one. It has an envelope of its own, because
	// Sound::render() stops the sound's once the sound has gone quiet, and the reverb rings on after that.
	int32_t sidechainOutput = 0;
	int32_t volumeInEffect = 0;
	ParamDescriptor postReverbVolume{};
	postReverbVolume.setToHaveParamOnly(params::GLOBAL_VOLUME_POST_REVERB_SEND);
	auto* cables = paramManager_.getPatchCableSet();
	const uint8_t cable = cables->getPatchCableIndex(PatchSource::SIDECHAIN, postReverbVolume);
	if (cable != 255) {
		volumeInEffect = cables->getModifiedPatchCableAmount(cable, params::GLOBAL_VOLUME_POST_REVERB_SEND);
	}
	if (volumeInEffect != 0) {
		reverbSidechain_.cloneFrom(&sound_->sidechain);
		if (sideChainHitPending != 0) {
			reverbSidechain_.registerHit(sideChainHitPending);
		}
		sidechainOutput =
		    reverbSidechain_.render(static_cast<uint16_t>(numSamples),
		                            paramManager_.getUnpatchedParamSet()->getValue(params::UNPATCHED_SIDECHAIN_SHAPE));
	}
	const int32_t positivePatchedValue = multiply_32x32_rshift32(sidechainOutput, volumeInEffect) + (1 << 29);
	// A cable that raises the volume can go past the top, where the firmware's own sum would wrap around
	return static_cast<int32_t>(std::min<int64_t>(
	    static_cast<int64_t>(positivePatchedValue >> 15) * (positivePatchedValue >> 14), 2147483647));
}

void SynthProcessor::releaseKey(ModelStackWithThreeMainThings* ms, int note) {
	sound_->noteOff(ms, note);
	// When it plays the lowest key in place of the one whose turn it is, the arpeggiator doesn't end that note with its key
	if (sound_->arpSettings.mode != ArpMode::OFF && !sound_->arpeggiator.hasAnyInputNotesActive()) {
		sound_->allNotesOff(ms);
	}
}

void SynthProcessor::handleMidiEvent(const BlockResampler::TimedMidiEvent& ev, ModelStackWithThreeMainThings* ms) {
#if DELUQ_PLUGIN
	if (deluq_.swap.keeps(ev) || (deluq_.silent && (ev.status & 0xF0u) == 0x90u && ev.data2 > 0)) {
		return;
	}
#endif
	const uint8_t msgType = ev.status & 0xF0u;
	const uint8_t ch = ev.channel & 0x0Fu;
	const int32_t fromChan = mpeEnabled_ ? static_cast<int32_t>(ch) : 16;

	if (msgType == 0x90u && ev.data2 > 0) {
		const int note = static_cast<int>(ev.data1 & 0x7Fu);
		heldPhysicalNotes_[ch].set(static_cast<std::size_t>(note));
		// If this note was sustained via pedal, retrigger cleanly by releasing the sustained state first
		if (sustainedNotes_[ch].test(static_cast<std::size_t>(note))) {
			sustainedNotes_[ch].reset(static_cast<std::size_t>(note));
			releaseKey(ms, note);
		}
		const int16_t* mpePtr = mpeEnabled_ ? channelMpeValues_[ch].data() : zeroMPEValues;
		sound_->noteOn(ms, note, mpePtr, 0, 0, 0, static_cast<int32_t>(ev.data2), fromChan);
	}
	else if (msgType == 0x80u || (msgType == 0x90u && ev.data2 == 0)) {
		const int note = static_cast<int>(ev.data1 & 0x7Fu);
		heldPhysicalNotes_[ch].reset(static_cast<std::size_t>(note));
		if (sustainPedalDown_[ch]) {
			sustainedNotes_[ch].set(static_cast<std::size_t>(note));
		}
		else {
			releaseKey(ms, note);
		}
	}
	else if (msgType == 0xE0u) { // Pitch Bend
		const uint32_t val14 = static_cast<uint32_t>(ev.data1 & 0x7Fu) | (static_cast<uint32_t>(ev.data2 & 0x7Fu) << 7);
		const int32_t val32 = (static_cast<int32_t>(val14) - 8192) << 18;
		if (mpeEnabled_) {
			channelMpeValues_[ch][X_PITCH_BEND] = static_cast<int16_t>(val32 >> 16);
			sound_->polyphonicExpressionEventOnChannelOrNote(val32, X_PITCH_BEND, ch, MIDICharacteristic::CHANNEL);
		}
		else {
			sound_->monophonicExpressionEvent(val32, X_PITCH_BEND);
		}
	}
	else if (msgType == 0xD0u) { // Channel Aftertouch
		const int32_t val32 = static_cast<int32_t>(ev.data1 & 0x7Fu) << 24;
		if (mpeEnabled_) {
			channelMpeValues_[ch][Z_PRESSURE] = static_cast<int16_t>(val32 >> 16);
			sound_->polyphonicExpressionEventOnChannelOrNote(val32, Z_PRESSURE, ch, MIDICharacteristic::CHANNEL);
		}
		else {
			sound_->monophonicExpressionEvent(val32, Z_PRESSURE);
		}
	}
	else if (msgType == 0xA0u) { // Polyphonic Aftertouch
		const int note = static_cast<int>(ev.data1 & 0x7Fu);
		const int32_t val32 = static_cast<int32_t>(ev.data2 & 0x7Fu) << 24;
		sound_->polyphonicExpressionEventOnChannelOrNote(val32, Z_PRESSURE, note, MIDICharacteristic::NOTE);
	}
	else if (msgType == 0xB0u) { // Control Change
		const uint8_t cc = ev.data1 & 0x7Fu;
		const uint8_t val = ev.data2 & 0x7Fu;
		if (cc == 64u) { // Sustain Pedal
			const bool down = (val >= 64u);
			const bool wasDown = sustainPedalDown_[ch];
			sustainPedalDown_[ch] = down;
			if (wasDown && !down) {
				// Release all notes held solely by sustain pedal on this channel
				for (int note = 0; note < 128; ++note) {
					if (sustainedNotes_[ch].test(static_cast<std::size_t>(note))) {
						sustainedNotes_[ch].reset(static_cast<std::size_t>(note));
						if (!heldPhysicalNotes_[ch].test(static_cast<std::size_t>(note))) {
							releaseKey(ms, note);
						}
					}
				}
			}
		}
		else if (cc == 1u) { // Mod Wheel -> monophonic Y expression (unipolar)
			const int32_t val32 = static_cast<int32_t>(val) << 24;
			sound_->monophonicExpressionEvent(val32, Y_SLIDE_TIMBRE);
		}
		else if (cc == 74u) { // MPE Slide / CC74 (bipolar)
			const int32_t val32 = (static_cast<int32_t>(val) - 64) << 25;
			if (mpeEnabled_) {
				channelMpeValues_[ch][Y_SLIDE_TIMBRE] = static_cast<int16_t>(val32 >> 16);
				sound_->polyphonicExpressionEventOnChannelOrNote(val32, Y_SLIDE_TIMBRE, ch,
				                                                 MIDICharacteristic::CHANNEL);
			}
			else {
				sound_->monophonicExpressionEvent(val32, Y_SLIDE_TIMBRE);
			}
		}
		else if (cc == 120u) { // All Sound Off
			sustainPedalDown_[ch] = false;
			heldPhysicalNotes_[ch].reset();
			sustainedNotes_[ch].reset();
			sound_->killAllVoices();
			sound_->arpeggiator.reset();
		}
		else if (cc == 123u) { // All Notes Off
			sustainPedalDown_[ch] = false;
			heldPhysicalNotes_[ch].reset();
			sustainedNotes_[ch].reset();
			sound_->allNotesOff(ms);
		}
	}
}

void SynthProcessor::updateTailLengthEstimate() noexcept {
	double tail = 0.25;
	auto* patched = paramManager_.getPatchedParamSet();
	if (patched != nullptr) {
		const int32_t rel = patched->getValue(params::LOCAL_ENV_0_RELEASE);
		const double relNorm = q31ToNormalized(rel);
		tail = std::max(tail, 0.1 + relNorm * 4.0);

		const int32_t revAmt = patched->getValue(params::GLOBAL_REVERB_AMOUNT);
		if (revAmt > -2100000000) {
			tail = std::max(tail, 1.5 + static_cast<double>(ctx_->reverb.getRoomSize()) * 4.5);
		}
		const int32_t delFb = patched->getValue(params::GLOBAL_DELAY_FEEDBACK);
		if (delFb > -2100000000) {
			tail = std::max(tail, 2.0 + q31ToNormalized(delFb) * 4.0);
		}
	}
	tailLengthSeconds_.store(tail, std::memory_order_relaxed);
}

double SynthProcessor::getTailLengthSeconds() const {
	return tailLengthSeconds_.load(std::memory_order_relaxed);
}

std::unique_ptr<ParsedPatchState> SynthProcessor::parseXmlToSnapshot(
    std::string_view xml, std::string_view patchName, std::shared_ptr<const EmbeddedAssetArchive> assetArchive) {
	if (xml.empty()) {
		return nullptr;
	}

	auto snap = std::make_unique<ParsedPatchState>();
	snap->assetArchive = std::move(assetArchive);
	std::string innerSoundXml;

	// Accept BOTH `<delugeVstState>` wrapper and raw `<sound>`/`<synth>` Deluge XML!
	// Parse root XML tag properly (skipping prolog/comments/whitespace) rather than substring matching,
	// so raw <sound> patches mentioning "delugeVstState" in comments/filenames are never misclassified.
	bool isWrapper = false;
	{
		std::size_t i = 0;
		while (i < xml.size()) {
			while (i < xml.size()
			       && (xml[i] == ' ' || xml[i] == '\t' || xml[i] == '\r' || xml[i] == '\n')) {
				++i;
			}
			if (i + 2 <= xml.size() && xml.substr(i, 2) == "<?") {
				const auto endPos = xml.find("?>", i + 2);
				if (endPos == std::string_view::npos) {
					break;
				}
				i = endPos + 2;
				continue;
			}
			if (i + 4 <= xml.size() && xml.substr(i, 4) == "<!--") {
				const auto endPos = xml.find("-->", i + 4);
				if (endPos == std::string_view::npos) {
					break;
				}
				i = endPos + 3;
				continue;
			}
			break;
		}
		if (i < xml.size() && xml[i] == '<') {
			constexpr std::string_view kWrapperTag = "<delugeVstState";
			if (xml.substr(i).starts_with(kWrapperTag)) {
				const std::size_t after = i + kWrapperTag.size();
				if (after == xml.size() || xml[after] == ' ' || xml[after] == '\t' || xml[after] == '\r'
				    || xml[after] == '\n' || xml[after] == '>' || xml[after] == '/') {
					isWrapper = true;
				}
			}
		}
	}

	if (isWrapper) {
		const juce::String juceXml(xml.data(), xml.size());
		auto parsed = juce::XmlDocument::parse(juceXml);
		if (parsed == nullptr || !parsed->hasTagName("delugeVstState")) {
			return nullptr;
		}
		snap->hasWrapperMeta = true;
		if (auto* vstEl = parsed->getChildByName("vstSettings")) {
			snap->mpeEnabled = vstEl->getBoolAttribute("mpe", false);
			snap->outputTrimDb = static_cast<float>(vstEl->getDoubleAttribute("outputTrimDb", 0.0));
			snap->arpBypass = vstEl->getBoolAttribute("arpBypass", false);
			snap->reverbModel = vstEl->getIntAttribute("reverbModel", 1);
			snap->reverbRoom = static_cast<float>(vstEl->getDoubleAttribute("reverbRoom", 0.6));
			snap->reverbDamp = static_cast<float>(vstEl->getDoubleAttribute("reverbDamp", 0.72));
			snap->reverbWidth = static_cast<float>(vstEl->getDoubleAttribute("reverbWidth", 1.0));
			snap->reverbHpf = static_cast<float>(vstEl->getDoubleAttribute("reverbHpf", 0.0));
			snap->reverbLpf = static_cast<float>(vstEl->getDoubleAttribute("reverbLpf", 1.0));
		}
		if (parsed->hasAttribute("patchName")) {
			snap->patchName = parsed->getStringAttribute("patchName").toStdString();
		}
		if (auto* soundEl = parsed->getChildByName("sound")) {
			innerSoundXml = soundEl->toString().toStdString();
		}
		else if (auto* synthEl = parsed->getChildByName("synth")) {
			innerSoundXml = synthEl->toString().toStdString();
		}
		else {
			return nullptr;
		}
	}
	else {
		innerSoundXml.assign(xml);
	}

	snap->scratchCtx = std::make_unique<EngineContext>();
	if (snap->assetArchive != nullptr && !snap->assetArchive->assets.empty()) {
		snap->audioBank = std::make_unique<EmbeddedAudioBank>();
	}
	{
		ScopedEngineContext scope(*snap->scratchCtx);
		snap->sound = std::make_unique<VstSound>();
		auto res = loadSoundPatchFromXml(innerSoundXml, *snap->scratchCtx, *snap->sound,
		                                 snap->paramManager, false, snap->assetArchive.get(),
		                                 snap->audioBank.get());

		if (res.error != Error::NONE) {
			return nullptr;
		}
		snap->warnings = std::move(res.warnings);
		snap->firmwareVersionText = formatFirmwareBadge(res.firmwareVersion);
	}

	if (snap->scratchCtx && snap->sound) {
		ScopedEngineContext scope(*snap->scratchCtx);
		snap->sourceXml = MemoryXMLSerializer::serializeSoundPatch(*snap->sound, snap->paramManager,
		                                                             *snap->scratchCtx);
	}
	if (!patchName.empty()) {
		snap->patchName.assign(patchName);
	}
	else if (snap->patchName == "Init Patch" && !snap->hasWrapperMeta) {
		snap->patchName = "Loaded XML";
	}
	return snap;
}

void SynthProcessor::applySnapshotToLiveEngine(ParsedPatchState& snap) {
	if (ctx_->stutterer.isStuttering(sound_.get())) {
		ctx_->stutterer.endStutter(nullptr); // the loop is of the sound before
	}
	swapSoundStateImpl(*snap.sound, *sound_, snap.paramManager, paramManager_, ctx_->firmwareSong(), liveAudioBank_,
	                   snap.audioBank);
#if DELUQ_PLUGIN
	deluq_.silent = snap.silent;
#endif

	if (snap.hasWrapperMeta) {
		mpeEnabled_ = snap.mpeEnabled;
		outputTrimDb_ = snap.outputTrimDb;
		arpBypass_ = snap.arpBypass;
		const auto model = static_cast<deluge::dsp::Reverb::Model>(std::clamp(snap.reverbModel, 0, 2));
		if (ctx_->reverb.getModel() != model) {
			ctx_->reverb.setModel(model);
		}
		ctx_->reverb.setRoomSize(snap.reverbRoom);
		ctx_->reverb.setDamping(snap.reverbDamp);
		ctx_->reverb.setWidth(snap.reverbWidth);
		ctx_->reverb.setHPF(snap.reverbHpf);
		ctx_->reverb.setLPF(snap.reverbLpf);
	}
	else {
		mpeEnabled_ = false;
		arpBypass_ = false;
	}
	stutterTrigger_ = false;
	wasTransportPlaying_ = false;
	lastArpSyncTick_ = -1;
	hasConsumedSideChainHit_ = false;
	lastConsumedSideChainHitTime_ = 0;

	paramBridge_.snapshotFromEngine(*sound_, paramManager_, *ctx_, mpeEnabled_, outputTrimDb_, arpBypass_,
	                                stutterTrigger_);
	if (snap.patchCableGen > 0) {
		livePresetGen_ = snap.patchCableGen;
	}
	else {
		++livePresetGen_;
	}
	appliedCommandSeq_ = 0u;
	hasLocalPatchCableEdits_ = false;
	for (int s = 0; s < kNumSources; ++s) {
		dx7AppliedSeq_[s] = snap.dx7Seq[s];
	}
	patchCableBridge_.publishSnapshot(paramManager_, livePresetGen_, appliedCommandSeq_, false);
	publishDx7TelemetryFromSound();
	updateTelemetryAtomics();

	for (auto& b : sustainedNotes_) {
		b.reset();
	}
	for (auto& b : heldPhysicalNotes_) {
		b.reset();
	}
	// The pedal stays as it is: the player's foot doesn't move when the preset changes
}

void SynthProcessor::applyPendingPresetOnAudioThread() {
	presetHandoff_.applyPending([this](ParsedPatchState& snap) {
		applySnapshotToLiveEngine(snap);
		appliedNotePatternSeq_ = snap.notePatternSeq;
	});
}

void SynthProcessor::drainRetiredSnapshots() {
	patchCableBridge_.drainRetiredNodes();
	presetHandoff_.reclaim();
}

void SynthProcessor::handOffPreset(std::unique_ptr<ParsedPatchState> snap) {
	paramBridge_.startEditsSinceLoad();
	presetHandoff_.publish(std::move(snap));
	if (isPrepared_.load(std::memory_order_acquire)) {
		scheduleSyncPollOnMessageThread();
		return;
	}
	// No audio thread is running (e.g. offline test / suspended host), so apply it here.
	patchCableBridge_.clearPendingCommandsOnConsumer();
	heldModCommand_.reset();
	{
		ScopedEngineContext scope(*ctx_);
		applyPendingPresetOnAudioThread();
	}
	drainRetiredSnapshots();
	paramBridge_.syncSnapshotToApvtsOnMessageThread(apvts_);
}

void SynthProcessor::handleAsyncUpdate() {
	if (!isTimerRunning()) {
		startTimerHz(30);
	}
	timerCallback();
}

void SynthProcessor::timerCallback() {
	drainRetiredSnapshots();
	if (presetHandoff_.hasPending()) {
		return;
	}
	if (paramBridge_.isSyncingFromPreset()) {
		paramBridge_.syncSnapshotToApvtsOnMessageThread(apvts_);
	}
	else if (paramBridge_.hasPendingModeSync()) {
		paramBridge_.syncModeFiltersToApvtsOnMessageThread(apvts_);
	}
	if (!isPrepared_.load(std::memory_order_acquire) && !presetHandoff_.hasPending()
	    && !paramBridge_.isSyncingFromPreset() && !paramBridge_.hasPendingModeSync()
	    && !presetHandoff_.hasRetired()
	    && patchCableBridge_.retiredNodeCountApprox() == 0u) {
		stopTimer();
	}
}

void SynthProcessor::scheduleSyncPollOnMessageThread() {
	if (juce::MessageManager::getInstanceWithoutCreating() == nullptr) {
		return;
	}
	if (juce::MessageManager::getInstance()->isThisTheMessageThread()) {
		if (!isTimerRunning()) {
			startTimerHz(30);
		}
	}
	else {
		// Safe: AsyncUpdater tracks lifetime via WeakReference / cancelPendingUpdate() in ~SynthProcessor().
		triggerAsyncUpdate();
	}
}

void SynthProcessor::flushPendingPresetForTesting() {
	std::lock_guard<std::mutex> stateLock(nonRtStateMutex_);
	{
		ScopedEngineContext scope(*ctx_);
		applyPendingPresetOnAudioThread();
	}
	drainRetiredSnapshots();
	paramBridge_.syncSnapshotToApvtsOnMessageThread(apvts_);
}

Error SynthProcessor::loadDelugeXmlPreset(std::string_view xml, std::string_view patchName) {
#if !DELUQ_PLUGIN
	if (isDeluqPreset(xml)) {
		std::lock_guard<std::mutex> lock(stateSnapshotMutex_);
		lastErrorText_ = "This preset is for the DeluQ plugin.";
		return Error::FILE_CORRUPTED;
	}
#endif
#if DELUQ_PLUGIN
	return deluq_.model.load(xml, patchName);
#else
	return loadDelugeState(xml, nullptr, patchName);
#endif
}

Error SynthProcessor::loadDelugeState(std::string_view xml, std::shared_ptr<const EmbeddedAssetArchive> assetArchive,
                                      std::string_view patchName) {
	std::lock_guard<std::mutex> stateLock(nonRtStateMutex_);
	drainRetiredSnapshots();
	auto snap = parseXmlToSnapshot(xml, patchName, std::move(assetArchive));
	if (!snap) {
		std::lock_guard<std::mutex> lock(stateSnapshotMutex_);
		lastErrorText_ = "Invalid or incompatible Deluge XML patch.";
		return Error::FILE_CORRUPTED;
	}
#if DELUQ_PLUGIN
	// The Deluge's own synths have a plugin of their own, by another developer; what plays here goes on
	if (!snap->sound || !snap->sound->hosted_) {
		snap.reset();
		std::lock_guard<std::mutex> lock(stateSnapshotMutex_);
		lastErrorText_ = deluq::kNotOurs;
		return Error::FILE_UNSUPPORTED;
	}
#endif

	{
		std::lock_guard<std::mutex> lock(stateSnapshotMutex_);
		// Unconditionally assign cachedAssetArchive_ so loading a plain v1 XML preset clears any stale archive.
		cachedAssetArchive_ = snap->assetArchive;
		cachedPatchXml_ = snap->sourceXml;
		cachedPatchName_ = snap->patchName;
		cachedFirmwareBadge_ = snap->firmwareVersionText;
		cachedWarnings_ = snap->warnings;
		lastErrorText_.clear();
		if (snap->sound) {
			liveNotePattern_ = snap->sound->arpSettings.notePattern;
			for (std::size_t i = 0; i < PATTERN_MAX_BUFFER_SIZE; ++i) {
				pendingNotePattern_[i].store(liveNotePattern_[i], std::memory_order_relaxed);
			}
			for (int s = 0; s < kNumSources; ++s) {
				dx7Shadow_[s] = Dx7ShadowEdit{};
				if (const DxPatch* dx = snap->sound->sources[s].dxPatch) {
					dx7Shadow_[s].engineMode = dx->engineMode;
					dx7Shadow_[s].opMask = static_cast<uint8_t>(dx->params[155] & 0x3Fu);
					dx7Shadow_[s].feedback = static_cast<uint8_t>(dx->params[135] & 0x07u);
				}
				dx7PendingPacked_[s].store(0u, std::memory_order_release);
				snap->dx7Seq[s] = dx7PendingSeq_[s].fetch_add(1u, std::memory_order_acq_rel) + 1u;
			}
		}
		notePatternModified_ = false;
		snap->notePatternSeq = notePatternPendingSeq_.fetch_add(1u, std::memory_order_acq_rel) + 1u;
		snap->patchCableGen = nonRtPresetGen_.fetch_add(1u, std::memory_order_acq_rel) + 1u;
		cachedBaseCableSnap_ = PatchCableSnapshot{};
		if (auto* pcs = snap->paramManager.getPatchCableSetAllowJibberish()) {
			const uint8_t count = std::min<uint8_t>(pcs->numPatchCables, static_cast<uint8_t>(kMaxNumPatchCables));
			const uint8_t usableCount = std::min<uint8_t>(pcs->numUsablePatchCables, count);
			cachedBaseCableSnap_.numCables = count;
			cachedBaseCableSnap_.numUsable = usableCount;
			for (uint8_t i = 0; i < count; ++i) {
				cachedBaseCableSnap_.cables[i].source = pcs->patchCables[i].from;
				cachedBaseCableSnap_.cables[i].destinationDescriptor =
				    pcs->patchCables[i].destinationParamDescriptor.data;
				cachedBaseCableSnap_.cables[i].polarity = pcs->patchCables[i].polarity;
				cachedBaseCableSnap_.cables[i].amountQ31 = pcs->patchCables[i].param.currentValue;
				cachedBaseCableSnap_.cables[i].usable = (i < usableCount);
			}
		}
		cachedBaseCableSnap_.presetGen = snap->patchCableGen;
		pendingModShadow_.clear();
		pendingWrapperMeta_ = snap->hasWrapperMeta;
		pendingMpeEnabled_ = snap->mpeEnabled;
		pendingOutputTrimDb_ = snap->outputTrimDb;
		pendingArpBypass_ = snap->arpBypass;
		pendingReverbModel_ = snap->reverbModel;
		pendingReverbRoom_ = snap->reverbRoom;
		pendingReverbDamp_ = snap->reverbDamp;
		pendingReverbWidth_ = snap->reverbWidth;
		pendingReverbHpf_ = snap->reverbHpf;
		pendingReverbLpf_ = snap->reverbLpf;
#if DELUQ_PLUGIN
		deluq_.loaded(*snap);
#endif
	}

	handOffPreset(std::move(snap));
	return Error::NONE;
}

void SynthProcessor::resetToInitPatch() {
	std::lock_guard<std::mutex> stateLock(nonRtStateMutex_);
	drainRetiredSnapshots();
	auto snap = std::make_unique<ParsedPatchState>();
	snap->scratchCtx = std::make_unique<EngineContext>();
	{
		ScopedEngineContext scope(*snap->scratchCtx);
		snap->sound = std::make_unique<VstSound>();
		snap->paramManager.setupWithPatching();
		VstSound::initParams(&snap->paramManager);
		snap->sound->setupAsDefaultSynth(&snap->paramManager);
		snap->sound->arpSettings.mode = ArpMode::OFF;
		snap->paramManager.ensureExpressionParamSetExists();
		ModelStackStorage msStorage;
		auto* ms = setupModelStackWithThreeMainThingsButNoNoteRow(msStorage.raw(), &snap->scratchCtx->firmwareSong(),
		                                                          snap->sound.get(), nullptr, &snap->paramManager);
		auto* pcs = snap->paramManager.getPatchCableSet();
		pcs->setupPatching(ms->addParamCollectionAndId(pcs, snap->paramManager.getPatchCableSetSummary(), 0));
		snap->sound->patcher.performInitialPatching(*snap->sound, snap->paramManager);
		snap->sound->reassessRenderSkippingStatus(ms->addSoundFlags());
		snap->sourceXml = MemoryXMLSerializer::serializeSoundPatch(*snap->sound, snap->paramManager,
		                                                             *snap->scratchCtx);
	}
	snap->patchName = "Init Default Synth";
	snap->firmwareVersionText = "c1.3.0";

	{
		std::lock_guard<std::mutex> lock(stateSnapshotMutex_);
		cachedAssetArchive_.reset();
		cachedPatchXml_ = snap->sourceXml;
		cachedPatchName_ = snap->patchName;
		cachedFirmwareBadge_ = snap->firmwareVersionText;
		cachedWarnings_.clear();
		lastErrorText_.clear();
		liveNotePattern_ = snap->sound->arpSettings.notePattern;
		for (std::size_t i = 0; i < PATTERN_MAX_BUFFER_SIZE; ++i) {
			pendingNotePattern_[i].store(liveNotePattern_[i], std::memory_order_relaxed);
		}
		for (int s = 0; s < kNumSources; ++s) {
			dx7Shadow_[s] = Dx7ShadowEdit{};
			if (const DxPatch* dx = snap->sound->sources[s].dxPatch) {
				dx7Shadow_[s].engineMode = dx->engineMode;
				dx7Shadow_[s].opMask = static_cast<uint8_t>(dx->params[155] & 0x3Fu);
				dx7Shadow_[s].feedback = static_cast<uint8_t>(dx->params[135] & 0x07u);
			}
			dx7PendingPacked_[s].store(0u, std::memory_order_release);
			snap->dx7Seq[s] = dx7PendingSeq_[s].fetch_add(1u, std::memory_order_acq_rel) + 1u;
		}
		notePatternModified_ = false;
		snap->notePatternSeq = notePatternPendingSeq_.fetch_add(1u, std::memory_order_acq_rel) + 1u;
		snap->patchCableGen = nonRtPresetGen_.fetch_add(1u, std::memory_order_acq_rel) + 1u;
		cachedBaseCableSnap_ = PatchCableSnapshot{};
		if (auto* pcs = snap->paramManager.getPatchCableSetAllowJibberish()) {
			const uint8_t count = std::min<uint8_t>(pcs->numPatchCables, static_cast<uint8_t>(kMaxNumPatchCables));
			const uint8_t usableCount = std::min<uint8_t>(pcs->numUsablePatchCables, count);
			cachedBaseCableSnap_.numCables = count;
			cachedBaseCableSnap_.numUsable = usableCount;
			for (uint8_t i = 0; i < count; ++i) {
				cachedBaseCableSnap_.cables[i].source = pcs->patchCables[i].from;
				cachedBaseCableSnap_.cables[i].destinationDescriptor =
				    pcs->patchCables[i].destinationParamDescriptor.data;
				cachedBaseCableSnap_.cables[i].polarity = pcs->patchCables[i].polarity;
				cachedBaseCableSnap_.cables[i].amountQ31 = pcs->patchCables[i].param.currentValue;
				cachedBaseCableSnap_.cables[i].usable = (i < usableCount);
			}
		}
		cachedBaseCableSnap_.presetGen = snap->patchCableGen;
		pendingModShadow_.clear();
		pendingWrapperMeta_ = false;
	}

	handOffPreset(std::move(snap));
}

std::string SynthProcessor::exportDelugeXmlPreset() {
	// Until APVTS has caught up with the latest loaded preset, it still holds the sound before
	const bool apvtsIsBehind = presetHandoff_.hasPending() || paramBridge_.isSyncingFromPreset();
	std::string baseXml;
	std::array<int8_t, PATTERN_MAX_BUFFER_SIZE> notePatternCopy{};
	bool notePatternDirty{false};
	std::array<Dx7ShadowEdit, kNumSources> dx7EditsCopy{};
	bool dx7Dirty{false};
	PatchCableSnapshot effectiveSnap;
	{
		std::lock_guard<std::mutex> lock(stateSnapshotMutex_);
		baseXml = cachedPatchXml_;
		notePatternCopy = liveNotePattern_;
		notePatternDirty = notePatternModified_;
		dx7EditsCopy = dx7Shadow_;
		for (const auto& ed : dx7EditsCopy) {
			if (ed.dirtyEngineMode || ed.dirtyOpMask || ed.dirtyFeedback) {
				dx7Dirty = true;
				break;
			}
		}
		effectiveSnap = buildEffectiveSnapshotLocked();
	}
	if (baseXml.empty()) {
		return {};
	}
#if DELUQ_PLUGIN
	const bool deluqKnobsTurned = deluq_.knobs.changed();
#else
	constexpr bool deluqKnobsTurned = false;
#endif
	// If APVTS is behind and no local knob, cable, notePattern, or DX7 edit happened,
	// return the exact loaded XML directly (preserves bit-identical XML export for untouched presets).
	if (apvtsIsBehind && !paramBridge_.hasEditsSinceLoad() && !effectiveSnap.hasLocalEdits && !notePatternDirty
	    && !dx7Dirty && !deluqKnobsTurned) {
		return baseXml;
	}
	auto tmpCtx = std::make_unique<EngineContext>();
	ScopedEngineContext scope(*tmpCtx);
	auto tmpSound = std::make_unique<VstSound>();
	ParamManagerForTimeline tmpPm;
	// Export needs only XML structure + parameter values; skipping embedded WAV/AIFF decoding and wavetable FFTs
	// avoids multi-hundred-millisecond work on every DAW auto-save while preserving fileName and zone metadata.
	auto res = loadSoundPatchFromXml(baseXml, *tmpCtx, *tmpSound, tmpPm, true, nullptr, nullptr);
	if (res.error != Error::NONE) {
		tmpSound->killAllVoices();
		tmpSound.reset();
		return baseXml;
	}
	{
		const bool mpeNow = (apvts_.getRawParameterValue("mpe_enabled")->load(std::memory_order_relaxed) >= 0.5f);
		const float trimNow = apvts_.getRawParameterValue("output_trim")->load(std::memory_order_relaxed);
		const bool arpBypassNow = (apvts_.getRawParameterValue("arp_bypass")->load(std::memory_order_relaxed) >= 0.5f);

		SynthParamBridge tmpBridge;
		tmpBridge.bind(apvts_);
		tmpBridge.snapshotFromEngine(*tmpSound, tmpPm, *tmpCtx, mpeNow, trimNow, arpBypassNow, false);
		tmpBridge.markSyncedForExport(apvtsIsBehind ? &paramBridge_ : nullptr);
		bool dummyMpe = mpeNow;
		float dummyTrim = trimNow;
		bool dummyArp = arpBypassNow;
		bool dummyStut = false;
		tmpBridge.applyDirtyParamsToEngine(*tmpSound, tmpPm, *tmpCtx, dummyMpe, dummyTrim, dummyArp, dummyStut);
		// Going into or out of FM has just switched the filters, as it did when the user went there. What they have chosen
		// since then stands, unless the host is yet to hear of that switch.
		if (!paramBridge_.hasPendingModeSync()) {
			tmpBridge.applyFilterModes(*tmpSound, apvtsIsBehind ? &paramBridge_ : nullptr);
		}
	}

	if (notePatternDirty) {
		tmpSound->arpSettings.notePattern = notePatternCopy;
	}
	if (dx7Dirty) {
		for (int s = 0; s < kNumSources; ++s) {
			const auto& ed = dx7EditsCopy[s];
			if ((ed.dirtyEngineMode || ed.dirtyOpMask || ed.dirtyFeedback) && tmpSound->sources[s].dxPatch != nullptr) {
				if (ed.dirtyEngineMode) {
					tmpSound->sources[s].dxPatch->setEngineMode(ed.engineMode);
				}
				if (ed.dirtyOpMask) {
					tmpSound->sources[s].dxPatch->params[155] =
					    static_cast<uint8_t>((tmpSound->sources[s].dxPatch->params[155] & ~0x3Fu) | (ed.opMask & 0x3Fu));
				}
				if (ed.dirtyFeedback) {
					tmpSound->sources[s].dxPatch->params[135] = static_cast<uint8_t>(ed.feedback & 0x07u);
				}
			}
		}
	}

	if (effectiveSnap.hasLocalEdits) {
		auto* pcs = tmpPm.getPatchCableSet();
		for (int32_t c = 0; c < kMaxNumPatchCables; ++c) {
			pcs->patchCables[c].param.deleteAutomationBasicForSetup();
			pcs->patchCables[c].from = PatchSource::NONE;
			pcs->patchCables[c].makeUnusable();
		}
		const uint8_t count = std::min<uint8_t>(effectiveSnap.numCables, static_cast<uint8_t>(kMaxNumPatchCables));
		pcs->numPatchCables = count;
		for (uint8_t c = 0; c < count; ++c) {
			const PatchCableEntry& src = effectiveSnap.cables[c];
			PatchCable& dst = pcs->patchCables[c];
			dst.from = src.source;
			dst.destinationParamDescriptor = ParamDescriptor(static_cast<int32_t>(src.destinationDescriptor));
			dst.polarity = src.polarity;
			dst.initAmount(std::clamp<int32_t>(src.amountQ31, -1073741824, 1073741824));
		}
		ModelStackStorage msStorage;
		auto* ms = setupModelStackWithThreeMainThingsButNoNoteRow(msStorage.raw(), &tmpCtx->firmwareSong(),
		                                                          tmpSound.get(),
		                                                          nullptr, &tmpPm);
		auto* msPatch = ms->addParamCollectionAndId(pcs, tmpPm.getPatchCableSetSummary(), 0);
		pcs->setupPatching(msPatch);
		tmpSound->patcher.performInitialPatching(*tmpSound, tmpPm);
		tmpSound->reassessRenderSkippingStatus(ms->addSoundFlags());
	}

#if DELUQ_PLUGIN
	deluq_.write(*tmpSound, tmpPm);
#endif
	std::string outXml = MemoryXMLSerializer::serializeSoundPatch(*tmpSound, tmpPm, *tmpCtx);
	tmpSound->killAllVoices();
	tmpSound.reset();
	return outXml;
}

void SynthProcessor::getStateInformation(juce::MemoryBlock& destData) {
#if DELUQ_PLUGIN
	if (deluq_.model.saveAsItCame(destData)) {
		return;
	}
	auto const deluqWhole = deluq_.model.whole();
#endif
	std::lock_guard<std::mutex> stateLock(nonRtStateMutex_);
	drainRetiredSnapshots();

	const bool apvtsIsBehind = presetHandoff_.hasPending() || paramBridge_.isSyncingFromPreset();
	std::string patchNameCopy;
	std::shared_ptr<const EmbeddedAssetArchive> archiveCopy;
	const auto hostValue = [this](const char* id) {
		return apvts_.getRawParameterValue(id)->load(std::memory_order_relaxed);
	};
	// A preset without plugin settings turns MPE and arp bypass off (see applySnapshotToLiveEngine()) and leaves the rest
	bool mpeNow = false;
	float trimNow = hostValue("output_trim");
	bool arpBypassNow = false;
	int revModel = static_cast<int>(std::lround(hostValue("reverb_model")));
	float revRoom = hostValue("reverb_room");
	float revDamp = hostValue("reverb_damp");
	float revWidth = hostValue("reverb_width");
	float revHpf = hostValue("reverb_hpf");
	float revLpf = hostValue("reverb_lpf");
	const auto hostHasLatest = [&](const char* id) { return !apvtsIsBehind || paramBridge_.isEditedSinceLoad(id); };
	{
		std::lock_guard<std::mutex> lock(stateSnapshotMutex_);
		archiveCopy = cachedAssetArchive_;
		patchNameCopy = cachedPatchName_;
		if (apvtsIsBehind && pendingWrapperMeta_) {
			mpeNow = pendingMpeEnabled_;
			arpBypassNow = pendingArpBypass_;
			trimNow = hostHasLatest("output_trim") ? trimNow : pendingOutputTrimDb_;
			revModel = hostHasLatest("reverb_model") ? revModel : pendingReverbModel_;
			revRoom = hostHasLatest("reverb_room") ? revRoom : pendingReverbRoom_;
			revDamp = hostHasLatest("reverb_damp") ? revDamp : pendingReverbDamp_;
			revWidth = hostHasLatest("reverb_width") ? revWidth : pendingReverbWidth_;
			revHpf = hostHasLatest("reverb_hpf") ? revHpf : pendingReverbHpf_;
			revLpf = hostHasLatest("reverb_lpf") ? revLpf : pendingReverbLpf_;
		}
	}
	if (hostHasLatest("mpe_enabled")) {
		mpeNow = hostValue("mpe_enabled") >= 0.5f;
	}
	if (hostHasLatest("arp_bypass")) {
		arpBypassNow = hostValue("arp_bypass") >= 0.5f;
	}

	const std::string soundXml = exportDelugeXmlPreset();
	std::string body = soundXml;
	if (auto pos = body.find("<sound"); pos != std::string::npos) {
		body = body.substr(pos);
	}

	auto escapeXmlAttr = [](std::string_view text) {
		std::string out;
		out.reserve(text.size() + 8);
		for (char c : text) {
			switch (c) {
			case '&':
				out.append("&amp;");
				break;
			case '<':
				out.append("&lt;");
				break;
			case '>':
				out.append("&gt;");
				break;
			case '"':
				out.append("&quot;");
				break;
			case '\'':
				out.append("&apos;");
				break;
			default:
				out.push_back(c);
				break;
			}
		}
		return out;
	};

	std::ostringstream ss;
	ss << "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n";
	ss << "<delugeVstState version=\"1\" patchName=\"" << escapeXmlAttr(patchNameCopy) << "\">\n";
	ss << "<vstSettings mpe=\"" << (mpeNow ? 1 : 0) << "\" outputTrimDb=\"" << trimNow << "\" arpBypass=\""
	   << (arpBypassNow ? 1 : 0) << "\" reverbModel=\"" << revModel << "\" reverbRoom=\"" << revRoom
	   << "\" reverbDamp=\"" << revDamp << "\" reverbWidth=\"" << revWidth << "\" reverbHpf=\"" << revHpf
	   << "\" reverbLpf=\"" << revLpf << "\""
#if DELUQ_PLUGIN
	   << deluq_.model.windowAttribute()
#endif
	   << " />\n";
	ss << body << "\n</delugeVstState>\n";

	const std::string full = ss.str();
	if (archiveCopy && !archiveCopy->assets.empty()) {
		std::string envErr;
		const std::vector<uint8_t> framed = serializeStateEnvelope(full, archiveCopy->assets, &envErr);
		if (framed.empty()) {
			std::lock_guard<std::mutex> lock(stateSnapshotMutex_);
			lastErrorText_ = envErr.empty() ? "Failed to serialize DVST v2 state envelope." : envErr;
			return;
		}
		destData.replaceAll(framed.data(), framed.size());
		return;
	}
	destData.replaceAll(full.data(), full.size());
}

void SynthProcessor::setStateInformation(const void* data, int sizeInBytes) {
	if (data == nullptr || sizeInBytes <= 0) {
		return;
	}
	const std::span<const uint8_t> rawBytes(static_cast<const uint8_t*>(data),
	                                        static_cast<std::size_t>(sizeInBytes));
	ParsedStateEnvelope env;
	std::string envErr;
	if (!parseStateEnvelope(rawBytes, env, &envErr, false)) {
		std::lock_guard<std::mutex> lock(stateSnapshotMutex_);
		lastErrorText_ = envErr.empty() ? "Malformed DVST state envelope." : envErr;
		return;
	}
	std::shared_ptr<const EmbeddedAssetArchive> archive;
	if (!env.assets.empty()) {
		auto mutableArchive = std::make_shared<EmbeddedAssetArchive>();
		mutableArchive->assets = std::move(env.assets);
		archive = std::move(mutableArchive);
	}
#if DELUQ_PLUGIN
	deluq_.model.hostLoads(env.xml, std::move(archive), juce::MemoryBlock(data, static_cast<std::size_t>(sizeInBytes)));
#else
	(void)loadDelugeState(env.xml, std::move(archive));
#endif
}

std::string SynthProcessor::getPatchName() const {
	std::lock_guard<std::mutex> lock(const_cast<std::mutex&>(stateSnapshotMutex_));
	return cachedPatchName_;
}

std::string SynthProcessor::getFirmwareBadge() const {
	std::lock_guard<std::mutex> lock(const_cast<std::mutex&>(stateSnapshotMutex_));
	return cachedFirmwareBadge_;
}

std::vector<std::string> SynthProcessor::getWarnings() const {
	std::lock_guard<std::mutex> lock(const_cast<std::mutex&>(stateSnapshotMutex_));
	return cachedWarnings_;
}

std::string SynthProcessor::getLastErrorText() const {
	std::lock_guard<std::mutex> lock(const_cast<std::mutex&>(stateSnapshotMutex_));
	return lastErrorText_;
}

std::array<int8_t, PATTERN_MAX_BUFFER_SIZE> SynthProcessor::getArpNotePattern() const {
	std::lock_guard<std::mutex> lock(const_cast<std::mutex&>(stateSnapshotMutex_));
	return liveNotePattern_;
}

void SynthProcessor::setArpNotePattern(const std::array<int8_t, PATTERN_MAX_BUFFER_SIZE>& pattern) {
	std::array<int8_t, PATTERN_MAX_BUFFER_SIZE> clamped{};
	for (std::size_t i = 0; i < PATTERN_MAX_BUFFER_SIZE; ++i) {
		clamped[i] = static_cast<int8_t>(std::clamp<int>(pattern[i], 0, 15));
	}
	if (!isPrepared_.load(std::memory_order_acquire)) {
		std::lock_guard<std::mutex> stateLock(nonRtStateMutex_);
		if (!isPrepared_.load(std::memory_order_acquire)) {
			std::lock_guard<std::mutex> lock(stateSnapshotMutex_);
			liveNotePattern_ = clamped;
			for (std::size_t i = 0; i < PATTERN_MAX_BUFFER_SIZE; ++i) {
				pendingNotePattern_[i].store(clamped[i], std::memory_order_relaxed);
			}
			notePatternModified_ = true;
			const uint32_t seq = notePatternPendingSeq_.fetch_add(1u, std::memory_order_acq_rel) + 1u;
			sound_->arpSettings.notePattern = clamped;
			sound_->rearrangeArpPattern();
			appliedNotePatternSeq_ = seq;
			return;
		}
	}
	std::lock_guard<std::mutex> lock(stateSnapshotMutex_);
	liveNotePattern_ = clamped;
	for (std::size_t i = 0; i < PATTERN_MAX_BUFFER_SIZE; ++i) {
		pendingNotePattern_[i].store(clamped[i], std::memory_order_relaxed);
	}
	notePatternModified_ = true;
	notePatternPendingSeq_.fetch_add(1u, std::memory_order_release);
}

bool SynthProcessor::drainPendingModCommandsOnAudioThread() {
	bool anyModified = false;
	bool anyProcessed = false;
	ModCommand cmd;
	const auto next = [&] {
		if (heldModCommand_) {
			cmd = *std::exchange(heldModCommand_, std::nullopt);
			return true;
		}
		return patchCableBridge_.popCommand(cmd);
	};
	while (next()) {
		if (cmd.presetGen > livePresetGen_) {
			// The preset was loaded after this block had looked for one: keep its first edit until it's taken
			heldModCommand_ = cmd;
			break;
		}
		if (cmd.presetGen != livePresetGen_) {
			continue;
		}
		bool didModify = false;
		(void)patchCableBridge_.applyCommandToEngine(cmd, *sound_, paramManager_, ctx_->firmwareSong(), false,
		                                             didModify);
		if (didModify) {
			anyModified = true;
			hasLocalPatchCableEdits_ = true;
		}
		appliedCommandSeq_ = std::max(appliedCommandSeq_, cmd.seq);
		anyProcessed = true;
	}
	if (anyModified) {
		ModelStackStorage msStorage;
		auto* ms = setupModelStackWithThreeMainThingsButNoNoteRow(msStorage.raw(), &ctx_->firmwareSong(), sound_.get(),
		                                                          nullptr,
		                                                          &paramManager_);
		auto* pcs = paramManager_.getPatchCableSet();
		pcs->setupPatching(ms->addParamCollectionAndId(pcs, paramManager_.getPatchCableSetSummary(), 0));
		sound_->patcher.performInitialPatching(*sound_, paramManager_);
		sound_->reassessRenderSkippingStatus(ms->addSoundFlags());
		patchCableBridge_.publishSnapshot(paramManager_, livePresetGen_, appliedCommandSeq_, hasLocalPatchCableEdits_);
		return true;
	}
	if (anyProcessed) {
		patchCableBridge_.publishSnapshot(paramManager_, livePresetGen_, appliedCommandSeq_, hasLocalPatchCableEdits_);
		return true;
	}
	return false;
}

PatchCableSnapshot SynthProcessor::buildEffectiveSnapshotLocked() const {
	// Caller holds stateSnapshotMutex_ (and typically nonRtStateMutex_).
	PatchCableSnapshot snap = patchCableBridge_.readSnapshot();
	const uint64_t expectedGen = nonRtPresetGen_.load(std::memory_order_acquire);
	if (snap.presetGen != expectedGen) {
		// Audio thread has not yet swapped the pending preset; start from cached base preset cables if available.
		PatchCableSnapshot pendingBase = cachedBaseCableSnap_;
		pendingBase.presetGen = expectedGen;
		pendingBase.appliedCommandSeq = 0;
		pendingBase.hasLocalEdits = false;
		for (const auto& cmd : pendingModShadow_) {
			if (cmd.presetGen == expectedGen) {
				PatchCableBridge::applyCommandToSnapshot(cmd, pendingBase);
			}
		}
		return pendingBase;
	}
	for (const auto& cmd : pendingModShadow_) {
		if (cmd.presetGen == snap.presetGen && cmd.seq > snap.appliedCommandSeq) {
			PatchCableBridge::applyCommandToSnapshot(cmd, snap);
		}
	}
	return snap;
}

bool SynthProcessor::pushModCommand(PatchSource from, uint32_t destDescriptor, int32_t amountQ31, Polarity polarity,
                                    bool setPolarity) {
	std::lock_guard<std::mutex> stateLock(nonRtStateMutex_);
	patchCableBridge_.drainRetiredNodes();

	ModCommand cmd;
	cmd.kind = (amountQ31 == 0) ? ModCommand::Kind::DeleteCable : ModCommand::Kind::UpsertCable;
	cmd.from = from;
	cmd.destDescriptor = destDescriptor;
	cmd.amountQ31 = std::clamp<int32_t>(amountQ31, -1073741824, 1073741824);
	cmd.polarity = polarity;
	cmd.setPolarity = setPolarity;

	if (!isPrepared_.load(std::memory_order_acquire)) {
		// Offline mode: apply directly onto live engine under nonRtStateMutex_.
		ScopedEngineContext scope(*ctx_);

		for (std::size_t i = 0; i < PATTERN_MAX_BUFFER_SIZE; ++i) {
			sound_->arpSettings.notePattern[i] = pendingNotePattern_[i].load(std::memory_order_relaxed);
		}
		sound_->rearrangeArpPattern();
		appliedNotePatternSeq_ = notePatternPendingSeq_.load(std::memory_order_acquire);
		applyPendingDx7EditsOnAudioThread();

		bool didModify = false;
		cmd.presetGen = livePresetGen_;
		{
			std::lock_guard<std::mutex> lock(stateSnapshotMutex_);
			cmd.seq = ++nextModCommandSeq_;
		}
		const bool ok =
		    patchCableBridge_.applyCommandToEngine(cmd, *sound_, paramManager_, ctx_->firmwareSong(), true, didModify);
		if (didModify) {
			hasLocalPatchCableEdits_ = true;
		}
		if (ok || didModify) {
			appliedCommandSeq_ = std::max(appliedCommandSeq_, cmd.seq);
			patchCableBridge_.publishSnapshot(paramManager_, livePresetGen_, appliedCommandSeq_,
			                                  hasLocalPatchCableEdits_);
			std::lock_guard<std::mutex> lock(stateSnapshotMutex_);
			pendingModShadow_.clear();
		}
		publishDx7TelemetryFromSound();
		updateTelemetryAtomics();
		return ok;
	}

	const uint64_t targetGen = nonRtPresetGen_.load(std::memory_order_acquire);
	cmd.presetGen = targetGen;
	{
		std::lock_guard<std::mutex> lock(stateSnapshotMutex_);
		const auto curSnap = buildEffectiveSnapshotLocked();
		if (cmd.kind == ModCommand::Kind::UpsertCable && cmd.amountQ31 != 0) {
			if (!canSourcePatchToParamWithSnapshot(cmd.from, cmd.destDescriptor, &curSnap)) {
				return false;
			}
			bool exists = false;
			for (uint8_t i = 0; i < curSnap.numCables; ++i) {
				if (curSnap.cables[i].source == cmd.from && curSnap.cables[i].destinationDescriptor == cmd.destDescriptor) {
					exists = true;
					break;
				}
			}
			if (!exists && curSnap.numCables >= kMaxNumPatchCables) {
				return false;
			}
		}
		else if (cmd.kind == ModCommand::Kind::DeleteCable) {
			bool exists = false;
			for (uint8_t i = 0; i < curSnap.numCables; ++i) {
				if (curSnap.cables[i].source == cmd.from && curSnap.cables[i].destinationDescriptor == cmd.destDescriptor) {
					exists = true;
					break;
				}
			}
			if (!exists) {
				return false;
			}
		}
		cmd.seq = ++nextModCommandSeq_;
		const PatchCableSnapshot liveSnap = patchCableBridge_.readSnapshot();
		std::erase_if(pendingModShadow_, [&](const ModCommand& old) {
			return old.presetGen != targetGen
			       || (liveSnap.presetGen == targetGen && old.seq <= liveSnap.appliedCommandSeq);
		});
		pendingModShadow_.push_back(cmd);
	}
	if (!patchCableBridge_.pushCommand(cmd)) {
		std::lock_guard<std::mutex> lock(stateSnapshotMutex_);
		if (!pendingModShadow_.empty() && pendingModShadow_.back().seq == cmd.seq) {
			pendingModShadow_.pop_back();
		}
		return false;
	}
	return true;
}

bool SynthProcessor::deleteModCable(PatchSource from, uint32_t destDescriptor) {
	return pushModCommand(from, destDescriptor, 0, Polarity::BIPOLAR, false);
}

bool SynthProcessor::clearModForDestination(uint32_t destDescriptor) {
	std::lock_guard<std::mutex> stateLock(nonRtStateMutex_);
	patchCableBridge_.drainRetiredNodes();

	ModCommand cmd;
	cmd.kind = ModCommand::Kind::ClearAllForDestination;
	cmd.destDescriptor = destDescriptor;

	if (!isPrepared_.load(std::memory_order_acquire)) {
		ScopedEngineContext scope(*ctx_);

		bool didModify = false;
		cmd.presetGen = livePresetGen_;
		{
			std::lock_guard<std::mutex> lock(stateSnapshotMutex_);
			cmd.seq = ++nextModCommandSeq_;
		}
		const bool ok =
		    patchCableBridge_.applyCommandToEngine(cmd, *sound_, paramManager_, ctx_->firmwareSong(), true, didModify);
		if (didModify) {
			hasLocalPatchCableEdits_ = true;
		}
		if (ok || didModify) {
			appliedCommandSeq_ = std::max(appliedCommandSeq_, cmd.seq);
			patchCableBridge_.publishSnapshot(paramManager_, livePresetGen_, appliedCommandSeq_,
			                                  hasLocalPatchCableEdits_);
			std::lock_guard<std::mutex> lock(stateSnapshotMutex_);
			pendingModShadow_.clear();
		}
		publishDx7TelemetryFromSound();
		updateTelemetryAtomics();
		return ok;
	}

	const uint64_t targetGen = nonRtPresetGen_.load(std::memory_order_acquire);
	cmd.presetGen = targetGen;
	{
		std::lock_guard<std::mutex> lock(stateSnapshotMutex_);
		const auto curSnap = buildEffectiveSnapshotLocked();
		bool hasDest = false;
		for (uint8_t i = 0; i < curSnap.numCables; ++i) {
			if (curSnap.cables[i].destinationDescriptor == cmd.destDescriptor) {
				hasDest = true;
				break;
			}
		}
		if (!hasDest) {
			return false;
		}
		cmd.seq = ++nextModCommandSeq_;
		const PatchCableSnapshot liveSnap = patchCableBridge_.readSnapshot();
		std::erase_if(pendingModShadow_, [&](const ModCommand& old) {
			return old.presetGen != targetGen
			       || (liveSnap.presetGen == targetGen && old.seq <= liveSnap.appliedCommandSeq);
		});
		pendingModShadow_.push_back(cmd);
	}
	if (!patchCableBridge_.pushCommand(cmd)) {
		std::lock_guard<std::mutex> lock(stateSnapshotMutex_);
		if (!pendingModShadow_.empty() && pendingModShadow_.back().seq == cmd.seq) {
			pendingModShadow_.pop_back();
		}
		return false;
	}
	return true;
}

bool SynthProcessor::canSourcePatchToParam(PatchSource source, uint32_t destDescriptor) const {
	std::lock_guard<std::mutex> lock(const_cast<std::mutex&>(stateSnapshotMutex_));
	const auto effective = buildEffectiveSnapshotLocked();
	return canSourcePatchToParamWithSnapshot(source, destDescriptor, &effective);
}

bool SynthProcessor::canSourcePatchToParamWithSnapshot(PatchSource source, uint32_t destDescriptor,
                                                       const PatchCableSnapshot* snapshotOverride) const {
	if (source == PatchSource::NONE || source == PatchSource::SOON || source == PatchSource::NOT_AVAILABLE) {
		return false;
	}
	ParamDescriptor desc(static_cast<int32_t>(destDescriptor));
	if (desc.isNull()) {
		return false;
	}
	const int32_t p = desc.getJustTheParam();
	if (p < 0 || p >= params::GLOBAL_NONE) {
		return false;
	}
	const PatchSource topSource = desc.isJustAParam() ? source : desc.getTopLevelSource();
	if (topSource == PatchSource::NONE || topSource == PatchSource::SOON || topSource == PatchSource::NOT_AVAILABLE) {
		return false;
	}
	if (source >= kFirstLocalSource && p >= params::FIRST_GLOBAL) {
		return false;
	}
	if (!desc.isJustAParam() && topSource >= kFirstLocalSource && p >= params::FIRST_GLOBAL) {
		return false;
	}
	if (p == params::GLOBAL_VOLUME_POST_FX) {
		return false;
	}
	if (p == params::GLOBAL_VOLUME_POST_REVERB_SEND && topSource != PatchSource::SIDECHAIN) {
		return false;
	}
	if (p == params::LOCAL_VOLUME
	    && ((topSource >= PatchSource::ENVELOPE_0 && topSource <= PatchSource::ENVELOPE_3)
	        || topSource == PatchSource::SIDECHAIN)) {
		return false;
	}
	if (p == params::LOCAL_PITCH_ADJUST && topSource == PatchSource::X) {
		return false;
	}

	// Filter/mode & sync checks read atomically from APVTS (safe from UI thread while audio thread runs).
	const int synthModeVal = static_cast<int>(std::lround(apvts_.getRawParameterValue("synth_mode")->load(std::memory_order_relaxed)));
	const auto synthMode = static_cast<SynthMode>(std::clamp(synthModeVal, 0, kNumSynthModes - 1));
	const int lpfChoice = static_cast<int>(std::lround(apvts_.getRawParameterValue("lpf_mode")->load(std::memory_order_relaxed)));
	const int hpfChoice = static_cast<int>(std::lround(apvts_.getRawParameterValue("hpf_mode")->load(std::memory_order_relaxed)));
	const int lfo1Sync = static_cast<int>(std::lround(apvts_.getRawParameterValue("lfo1_sync")->load(std::memory_order_relaxed)));

	switch (p) {
	case params::LOCAL_OSC_A_PHASE_WIDTH:
	case params::LOCAL_OSC_B_PHASE_WIDTH:
	case params::LOCAL_NOISE_VOLUME:
		if (synthMode == SynthMode::FM) {
			return false;
		}
		break;
	case params::LOCAL_OSC_A_VOLUME:
	case params::LOCAL_OSC_B_VOLUME:
		if (synthMode == SynthMode::RINGMOD) {
			return false;
		}
		break;
	case params::LOCAL_CARRIER_0_FEEDBACK:
	case params::LOCAL_CARRIER_1_FEEDBACK:
	case params::LOCAL_MODULATOR_0_VOLUME:
	case params::LOCAL_MODULATOR_0_PITCH_ADJUST:
	case params::LOCAL_MODULATOR_0_FEEDBACK:
	case params::LOCAL_MODULATOR_1_VOLUME:
	case params::LOCAL_MODULATOR_1_PITCH_ADJUST:
	case params::LOCAL_MODULATOR_1_FEEDBACK:
		if (synthMode != SynthMode::FM) {
			return false;
		}
		break;
	case params::LOCAL_LPF_FREQ:
	case params::LOCAL_LPF_MORPH:
	case params::LOCAL_LPF_RESONANCE:
		if (lpfChoice == 5) { // Off
			return false;
		}
		break;
	case params::LOCAL_HPF_FREQ:
	case params::LOCAL_HPF_MORPH:
	case params::LOCAL_HPF_RESONANCE:
		if (hpfChoice == 3) { // Off
			return false;
		}
		break;
	case params::GLOBAL_LFO_FREQ_1:
		if (lfo1Sync != 0) {
			return false;
		}
		break;
	default:
		break;
	}

	if (!desc.isJustAParam()) {
		const PatchCableSnapshot fallbackSnap =
		    (snapshotOverride == nullptr) ? patchCableBridge_.readSnapshot() : PatchCableSnapshot{};
		const PatchCableSnapshot& snap = (snapshotOverride != nullptr) ? *snapshotOverride : fallbackSnap;
		const ParamDescriptor targetDesc = desc.getDestination();
		const PatchSource bottom = desc.getBottomLevelSource();
		bool foundTarget = false;
		for (uint8_t i = 0; i < snap.numCables; ++i) {
			if (snap.cables[i].source == bottom && snap.cables[i].destinationDescriptor == targetDesc.data) {
				foundTarget = true;
				break;
			}
		}
		if (!foundTarget) {
			return false;
		}
	}
	return true;
}

void SynthProcessor::updateTelemetryAtomics() noexcept {
	currentSynthMode_.store(static_cast<int>(sound_->synthMode), std::memory_order_relaxed);
	activeVoiceCount_.store(static_cast<int>(sound_->numActiveVoices()), std::memory_order_relaxed);

	// LFO phases normalized [0, 1): LFO1/LFO3 global, LFO2/LFO4 from newest active voice (if any).
	auto normPhase = [](uint32_t p) noexcept -> float {
		return static_cast<float>(static_cast<double>(p) / 4294967296.0);
	};
	lfoPhase_[0].store(normPhase(sound_->globalLFO1.phase), std::memory_order_relaxed);
	lfoPhase_[2].store(normPhase(sound_->globalLFO3.phase), std::memory_order_relaxed);

	const auto& voices = sound_->voices();
	if (!voices.empty()) {
		const Voice* newest = voices.back().get();
		if (newest != nullptr) {
			lfoPhase_[1].store(normPhase(newest->lfo2.phase), std::memory_order_relaxed);
			lfoPhase_[3].store(normPhase(newest->lfo4.phase), std::memory_order_relaxed);
		}
	}
	else {
		lfoPhase_[1].store(0.0f, std::memory_order_relaxed);
		lfoPhase_[3].store(0.0f, std::memory_order_relaxed);
	}

	// Envelopes 0..3: max normalized [0, 1] across active voices (Envelope::lastValue is in [0, 2^31 - 1]).
	std::array<float, 4> envMax{0.0f, 0.0f, 0.0f, 0.0f};
	for (const auto& v : voices) {
		if (v == nullptr) {
			continue;
		}
		for (int e = 0; e < 4; ++e) {
			if (v->envelopes[e].state != EnvelopeStage::OFF) {
				const float norm = static_cast<float>(
				    std::clamp(static_cast<double>(v->envelopes[e].lastValue) / 2147483647.0, 0.0, 1.0));
				envMax[static_cast<std::size_t>(e)] = std::max(envMax[static_cast<std::size_t>(e)], norm);
			}
		}
	}
	for (int e = 0; e < 4; ++e) {
		envLevel_[static_cast<std::size_t>(e)].store(envMax[static_cast<std::size_t>(e)], std::memory_order_relaxed);
	}

	// Compressor gain reduction dB (6.2 fixed point -> float dB)
	compGrDb_.store(static_cast<float>(sound_->compressor.gainReduction) * 0.25f, std::memory_order_relaxed);

	// Sidechain duck gain [0..1] (1.0 when inactive or not patched to anything)
	float duckGain = 1.0f;
	auto* pcs = paramManager_.getPatchCableSetAllowJibberish();
	if (pcs != nullptr && pcs->isSourcePatchedToSomething(PatchSource::SIDECHAIN)) {
		const int32_t scVal = sound_->globalSourceValues[util::to_underlying(PatchSource::SIDECHAIN)];
		// SideChain::render outputs [-ONE_Q31, 0]
		const double frac = std::clamp(-static_cast<double>(scVal) / 2147483648.0, 0.0, 1.0);
		duckGain = static_cast<float>(std::clamp(1.0 - frac, 0.0, 1.0));
	}
	sidechainDuckGain_.store(duckGain, std::memory_order_relaxed);

	// 10-bit stage active mask matching the 10 FX stages:
	// bit 0: Dual Filter, bit 1: Drive & Fold, bit 2: Lo-Fi Crush, bit 3: ModFX/Grain, bit 4: 2-Band EQ,
	// bit 5: Delay, bit 6: Stutter, bit 7: Reverb, bit 8: Compressor, bit 9: Sidechain Duck
	uint16_t mask = 0u;
	auto* patched = paramManager_.getPatchedParamSet();
	auto* unpatched = paramManager_.getUnpatchedParamSet();
	if (sound_->hasFilters()) {
		const q31_t lpfFreq = patched->getValue(params::LOCAL_LPF_FREQ);
		const q31_t lpfMorph = patched->getValue(params::LOCAL_LPF_MORPH);
		const q31_t hpfFreq = patched->getValue(params::LOCAL_HPF_FREQ);
		const q31_t hpfMorph = patched->getValue(params::LOCAL_HPF_MORPH);
		const bool lpfActive = (sound_->lpfMode != FilterMode::OFF)
		                       && (sound_->lpfMode == FilterMode::TRANSISTOR_24DB_DRIVE || lpfFreq < 2147483602
		                           || lpfMorph > NEGATIVE_ONE_Q31
		                           || (pcs != nullptr && pcs->doesParamHaveSomethingPatchedToIt(params::LOCAL_LPF_FREQ)));
		const bool hpfActive = (sound_->hpfMode != FilterMode::OFF)
		                       && (hpfFreq > NEGATIVE_ONE_Q31 || hpfMorph > NEGATIVE_ONE_Q31
		                           || (pcs != nullptr && pcs->doesParamHaveSomethingPatchedToIt(params::LOCAL_HPF_FREQ)));
		if (lpfActive || hpfActive) {
			mask |= (1u << 0);
		}
	}
	if (patched->getValue(params::LOCAL_FOLD) > NEGATIVE_ONE_Q31 || sound_->clippingAmount > 0) {
		mask |= (1u << 1);
	}
	if (sound_->isSRREnabled(&paramManager_) || sound_->isBitcrushingEnabled(&paramManager_)) {
		mask |= (1u << 2);
	}
	if (sound_->modFXType_ != ModFXType::NONE) {
		mask |= (1u << 3);
	}
	if (sound_->hasBassAdjusted(&paramManager_) || sound_->hasTrebleAdjusted(&paramManager_)) {
		mask |= (1u << 4);
	}
	if (patched->getValue(params::GLOBAL_DELAY_FEEDBACK) > NEGATIVE_ONE_Q31 || sound_->delay.isActive()) {
		mask |= (1u << 5);
	}
	if (ctx_->stutterer.isStuttering(sound_.get())) {
		mask |= (1u << 6);
	}
	if (patched->getValue(params::GLOBAL_REVERB_AMOUNT) > NEGATIVE_ONE_Q31) {
		mask |= (1u << 7);
	}
	if (unpatched->getValue(params::UNPATCHED_COMPRESSOR_THRESHOLD) > 0) {
		mask |= (1u << 8);
	}
	if (sound_->sideChainSendLevel > 0 || (pcs != nullptr && pcs->isSourcePatchedToSomething(PatchSource::SIDECHAIN))) {
		mask |= (1u << 9);
	}
	stageActiveMask_.store(mask, std::memory_order_relaxed);

	// Arp step index 0..15 or -1 when inactive
	int stepIdx = -1;
	if (!arpBypass_ && sound_->arpSettings.mode != ArpMode::OFF && sound_->arpeggiator.hasAnyInputNotesActive()) {
		stepIdx = static_cast<int>(sound_->arpeggiator.getCurrentSequenceStepIndex() % PATTERN_MAX_BUFFER_SIZE);
	}
	arpStepIndex_.store(stepIdx, std::memory_order_relaxed);
}

void SynthProcessor::publishDx7TelemetryFromSound() noexcept {
	for (int s = 0; s < kNumSources; ++s) {
		const bool isDx7 = (sound_->sources[s].oscType == OscType::DX7);
		uint8_t engineMode = 0;
		uint8_t algo = 1;
		uint8_t fb = 0;
		uint8_t opMask = 0x3Fu;
		if (const DxPatch* dx = sound_->sources[s].dxPatch) {
			engineMode = dx->engineMode;
			algo = static_cast<uint8_t>(std::clamp<int>(dx->params[134] + 1, 1, 32));
			fb = static_cast<uint8_t>(dx->params[135] & 0x07u);
			opMask = static_cast<uint8_t>(dx->params[155] & 0x3Fu);
		}
		const uint32_t packed = (isDx7 ? 0x80000000u : 0u)
		                        | (static_cast<uint32_t>(engineMode) << 24)
		                        | (static_cast<uint32_t>(algo) << 16)
		                        | (static_cast<uint32_t>(fb) << 8)
		                        | static_cast<uint32_t>(opMask);
		dx7TelemetryPacked_[s].store(packed, std::memory_order_relaxed);
	}
}

void SynthProcessor::applyPendingDx7EditsOnAudioThread() noexcept {
	for (int s = 0; s < kNumSources; ++s) {
		const uint32_t seq = dx7PendingSeq_[s].load(std::memory_order_acquire);
		if (seq == dx7AppliedSeq_[s]) {
			continue;
		}
		dx7AppliedSeq_[s] = seq;
		DxPatch* dx = sound_->sources[s].dxPatch;
		if (dx == nullptr) {
			continue;
		}
		const uint32_t packed = dx7PendingPacked_[s].load(std::memory_order_relaxed);
		if ((packed & 0xE0000000u) == 0u) {
			continue;
		}
		if ((packed & 0x80000000u) != 0u) {
			dx->setEngineMode(static_cast<int>((packed >> 24) & 0x03u));
		}
		if ((packed & 0x40000000u) != 0u) {
			const uint8_t opMask = static_cast<uint8_t>(packed & 0x3Fu);
			dx->params[155] = static_cast<uint8_t>((dx->params[155] & ~0x3Fu) | opMask);
		}
		if ((packed & 0x20000000u) != 0u) {
			const uint8_t fb = static_cast<uint8_t>((packed >> 8) & 0x07u);
			dx->params[135] = fb;
		}
		sound_->sources[s].dxPatchChanged = true;
	}
}

Dx7TelemetryState SynthProcessor::getDx7Telemetry(int sourceIndex) const noexcept {
	Dx7TelemetryState out;
	const int idx = std::clamp(sourceIndex, 0, kNumSources - 1);
	const uint32_t packed0 = dx7TelemetryPacked_[0].load(std::memory_order_relaxed);
	const uint32_t packed1 = dx7TelemetryPacked_[1].load(std::memory_order_relaxed);
	const uint32_t sel = dx7TelemetryPacked_[static_cast<std::size_t>(idx)].load(std::memory_order_relaxed);
	out.osc1IsDx7 = (packed0 & 0x80000000u) != 0u;
	out.osc2IsDx7 = (packed1 & 0x80000000u) != 0u;
	out.engineMode = static_cast<uint8_t>(std::clamp<uint32_t>((sel >> 24) & 0x03u, 0u, 2u));
	out.algorithm = static_cast<uint8_t>(std::clamp<uint32_t>((sel >> 16) & 0xFFu, 1u, 32u));
	out.feedback = static_cast<uint8_t>((sel >> 8) & 0x07u);
	out.opMask = static_cast<uint8_t>(sel & 0x3Fu);

	const uint32_t pendingSeq = dx7PendingSeq_[static_cast<std::size_t>(idx)].load(std::memory_order_acquire);
	const uint32_t pendingPacked = dx7PendingPacked_[static_cast<std::size_t>(idx)].load(std::memory_order_acquire);
	if (pendingSeq != 0u && (pendingPacked & 0xE0000000u) != 0u) {
		std::lock_guard<std::mutex> lock(const_cast<std::mutex&>(stateSnapshotMutex_));
		const auto& ed = dx7Shadow_[static_cast<std::size_t>(idx)];
		if (ed.dirtyEngineMode) {
			out.engineMode = ed.engineMode;
		}
		if (ed.dirtyFeedback) {
			out.feedback = ed.feedback;
		}
		if (ed.dirtyOpMask) {
			out.opMask = ed.opMask;
		}
	}
	return out;
}

void SynthProcessor::setDx7EngineMode(int sourceIndex, uint8_t engineMode) {
	const int idx = std::clamp(sourceIndex, 0, kNumSources - 1);
	const uint8_t clamped = static_cast<uint8_t>(std::min<uint8_t>(engineMode, 2u));
	std::lock_guard<std::mutex> stateLock(nonRtStateMutex_);
	uint32_t packed = 0;
	{
		std::lock_guard<std::mutex> lock(stateSnapshotMutex_);
		dx7Shadow_[static_cast<std::size_t>(idx)].engineMode = clamped;
		dx7Shadow_[static_cast<std::size_t>(idx)].dirtyEngineMode = true;
		const auto& ed = dx7Shadow_[static_cast<std::size_t>(idx)];
		packed = (ed.dirtyEngineMode ? 0x80000000u : 0u)
		         | (ed.dirtyOpMask ? 0x40000000u : 0u)
		         | (ed.dirtyFeedback ? 0x20000000u : 0u)
		         | (static_cast<uint32_t>(ed.engineMode) << 24)
		         | (static_cast<uint32_t>(ed.feedback) << 8)
		         | static_cast<uint32_t>(ed.opMask);
	}
	dx7PendingPacked_[static_cast<std::size_t>(idx)].store(packed, std::memory_order_release);
	dx7PendingSeq_[static_cast<std::size_t>(idx)].fetch_add(1u, std::memory_order_release);
	if (!isPrepared_.load(std::memory_order_acquire)) {
		ScopedEngineContext scope(*ctx_);
		applyPendingPresetOnAudioThread();
		for (std::size_t i = 0; i < PATTERN_MAX_BUFFER_SIZE; ++i) {
			sound_->arpSettings.notePattern[i] = pendingNotePattern_[i].load(std::memory_order_relaxed);
		}
		appliedNotePatternSeq_ = notePatternPendingSeq_.load(std::memory_order_acquire);
		applyPendingDx7EditsOnAudioThread();
		publishDx7TelemetryFromSound();
	}
}

void SynthProcessor::setDx7OpMask(int sourceIndex, uint8_t opMask6Bits) {
	const int idx = std::clamp(sourceIndex, 0, kNumSources - 1);
	const uint8_t clamped = static_cast<uint8_t>(opMask6Bits & 0x3Fu);
	std::lock_guard<std::mutex> stateLock(nonRtStateMutex_);
	uint32_t packed = 0;
	{
		std::lock_guard<std::mutex> lock(stateSnapshotMutex_);
		dx7Shadow_[static_cast<std::size_t>(idx)].opMask = clamped;
		dx7Shadow_[static_cast<std::size_t>(idx)].dirtyOpMask = true;
		const auto& ed = dx7Shadow_[static_cast<std::size_t>(idx)];
		packed = (ed.dirtyEngineMode ? 0x80000000u : 0u)
		         | (ed.dirtyOpMask ? 0x40000000u : 0u)
		         | (ed.dirtyFeedback ? 0x20000000u : 0u)
		         | (static_cast<uint32_t>(ed.engineMode) << 24)
		         | (static_cast<uint32_t>(ed.feedback) << 8)
		         | static_cast<uint32_t>(ed.opMask);
	}
	dx7PendingPacked_[static_cast<std::size_t>(idx)].store(packed, std::memory_order_release);
	dx7PendingSeq_[static_cast<std::size_t>(idx)].fetch_add(1u, std::memory_order_release);
	if (!isPrepared_.load(std::memory_order_acquire)) {
		ScopedEngineContext scope(*ctx_);
		applyPendingPresetOnAudioThread();
		for (std::size_t i = 0; i < PATTERN_MAX_BUFFER_SIZE; ++i) {
			sound_->arpSettings.notePattern[i] = pendingNotePattern_[i].load(std::memory_order_relaxed);
		}
		appliedNotePatternSeq_ = notePatternPendingSeq_.load(std::memory_order_acquire);
		applyPendingDx7EditsOnAudioThread();
		publishDx7TelemetryFromSound();
	}
}

void SynthProcessor::setDx7Feedback(int sourceIndex, uint8_t feedback0To7) {
	const int idx = std::clamp(sourceIndex, 0, kNumSources - 1);
	const uint8_t clamped = static_cast<uint8_t>(std::min<uint8_t>(feedback0To7, 7u));
	std::lock_guard<std::mutex> stateLock(nonRtStateMutex_);
	uint32_t packed = 0;
	{
		std::lock_guard<std::mutex> lock(stateSnapshotMutex_);
		dx7Shadow_[static_cast<std::size_t>(idx)].feedback = clamped;
		dx7Shadow_[static_cast<std::size_t>(idx)].dirtyFeedback = true;
		const auto& ed = dx7Shadow_[static_cast<std::size_t>(idx)];
		packed = (ed.dirtyEngineMode ? 0x80000000u : 0u)
		         | (ed.dirtyOpMask ? 0x40000000u : 0u)
		         | (ed.dirtyFeedback ? 0x20000000u : 0u)
		         | (static_cast<uint32_t>(ed.engineMode) << 24)
		         | (static_cast<uint32_t>(ed.feedback) << 8)
		         | static_cast<uint32_t>(ed.opMask);
	}
	dx7PendingPacked_[static_cast<std::size_t>(idx)].store(packed, std::memory_order_release);
	dx7PendingSeq_[static_cast<std::size_t>(idx)].fetch_add(1u, std::memory_order_release);
	if (!isPrepared_.load(std::memory_order_acquire)) {
		ScopedEngineContext scope(*ctx_);
		applyPendingPresetOnAudioThread();
		for (std::size_t i = 0; i < PATTERN_MAX_BUFFER_SIZE; ++i) {
			sound_->arpSettings.notePattern[i] = pendingNotePattern_[i].load(std::memory_order_relaxed);
		}
		appliedNotePatternSeq_ = notePatternPendingSeq_.load(std::memory_order_acquire);
		applyPendingDx7EditsOnAudioThread();
		publishDx7TelemetryFromSound();
	}
}

juce::AudioProcessorEditor* SynthProcessor::createEditor() {
#if DELUQ_PLUGIN
	return new deluq::DeluqEditor(*this);
#else
	return new SynthEditor(*this);
#endif
}

} // namespace deluge::vst

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() {
	return new deluge::vst::SynthProcessor();
}
