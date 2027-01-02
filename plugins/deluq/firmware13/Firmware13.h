// Drives the engine of the Deluge firmware 1.3 (engine/), with DeluQ's six synths in it, for DeluQ's shell (../DeluqEngine.h). It was the
// greater part of deluge-vst's SynthProcessor, by @wargoth.
//
// Without Controls it plays the Deluge's own synths too, and the whole of their sound is a processor's parameters: so the tests use it, and
// so the Deluge's synth screens will. DeluQ plays only its six.
#pragma once

#include "common/block_resampler.h"
#include "common/param_bridge.h"
#include "common/patch_cable_bridge.h"
#include "common/preset_handoff.h"
#include "common/transport_sync.h"
#include "host_shim/embedded_audio_bank.h"
#include "host_shim/engine_context.h"
#include "host_shim/model/song/song.h"
#include "host_shim/vst_sound.h"
#include "modulation/params/param_manager.h"
#include "modulation/sidechain/sidechain.h"
#include "plugins/deluq/DeluqEngine.h"
#include "plugins/deluq/firmware13/Swap.h"
#include <array>
#include <atomic>
#include <bitset>
#include <cstdint>
#include <juce_audio_processors/juce_audio_processors.h>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace deluge::vst {

/// Lightweight parsed Deluge synth patch snapshot created off-thread and swapped lock-free
/// onto the audio thread without reallocating VoicePool or FX delay/grain slabs (§2.4).
struct ParsedPatchState {
	ParsedPatchState() = default;
	~ParsedPatchState(); // tears the sound down inside scratchCtx

	std::unique_ptr<EngineContext> scratchCtx;
	std::unique_ptr<EmbeddedAudioBank> audioBank; // MUST be declared BEFORE sound so sound destructs first
	std::unique_ptr<VstSound> sound;
	ParamManagerForTimeline paramManager;
	std::shared_ptr<const EmbeddedAssetArchive> assetArchive; // Off-thread only (never touched by RT thread)
	std::string sourceXml;
	std::string patchName{"Init Patch"};
	std::string firmwareVersionText{"c1.3.0"};
	std::vector<std::string> warnings;

	// Optional VST3 wrapper settings
	bool hasWrapperMeta{false};
	bool mpeEnabled{false};
	float outputTrimDb{0.0f};
	bool arpBypass{false};
	int reverbModel{static_cast<int>(deluge::dsp::Reverb::Model::MUTABLE)};
	float reverbRoom{0.6f};
	float reverbDamp{0.72f};
	float reverbWidth{1.0f};
	float reverbHpf{0.0f};
	float reverbLpf{1.0f};
	uint32_t notePatternSeq{0};
	uint64_t patchCableGen{0};
	std::array<uint32_t, kNumSources> dx7Seq{};
	bool silent{false}; // stands in for a sound that this version can't play

	ParsedPatchState* nextRetired{nullptr};
};

struct Dx7TelemetryState {
	bool osc1IsDx7{false};
	bool osc2IsDx7{false};
	uint8_t engineMode{0};    // 0: Auto, 1: Modern, 2: MkI
	uint8_t algorithm{1};     // 1..32
	uint8_t feedback{0};      // 0..7
	uint8_t opMask{0x3Fu};    // 6-bit OP1..OP6 enable mask
};

class Firmware13 final : public deluq::Engine, private juce::AsyncUpdater, private juce::Timer {
public:
	/// DeluQ's. The parameters of the Deluge's sound around the synth work inside, where a host doesn't see them.
	explicit Firmware13(const deluq::Controls& controls);
	/// For every synth: `parameters` gets the sound's parameters.
	explicit Firmware13(juce::AudioProcessor& parameters);
	~Firmware13() override;

	deluq::Read load(std::string_view text, const deluq::Assets& assets, std::string_view name, bool silent,
	                 const std::function<void(const deluq::Loaded&)>& loaded) override;
	bool open(const void* state, int size, std::string& text, deluq::Assets& assets) override;
	[[nodiscard]] std::string name() const override { return getPatchName(); }
	[[nodiscard]] std::string lastError() const override { return getLastErrorText(); }
	int prepare(double rate, int frames) override;
	void release() override;
	[[nodiscard]] int latency() const override { return resampler_.getLatencySamples(); }
	[[nodiscard]] double tailSeconds() const override { return tailLengthSeconds_.load(std::memory_order_relaxed); }
	void midi(int at, const uint8_t* bytes, int size) override;
	void tempo(juce::AudioPlayHead* host) override;
	void render(float* left, float* right, int frames) override;
	std::string preset() override { return exportDelugeXmlPreset(); }
	void save(juce::MemoryBlock& state, std::string_view more) override;

	/// The eight knobs, before a render, as the eight params of sound number `sound` have them. One that is for another sound waits.
	static void playControls(const deluq::Controls& controls, uint64_t sound, UnpatchedParamSet& params);

	/// Loads a raw Deluge `<sound>`/`<synth>` XML (or `<delugeVstState>` wrapper) off-thread and schedules
	/// lock-free swap onto the audio thread. Returns Error::NONE on valid XML.
	Error loadDelugeXmlPreset(std::string_view xml, std::string_view patchName = {});
	Error loadDelugeState(std::string_view xml, std::shared_ptr<const EmbeddedAssetArchive> assetArchive,
	                      std::string_view patchName = {});
	void resetToInitPatch();
	std::string exportDelugeXmlPreset();

	juce::AudioProcessorValueTreeState& getApvts() noexcept { return apvts_; }
	SynthParamBridge& getParamBridge() noexcept { return paramBridge_; }
	PatchCableBridge& getPatchCableBridge() noexcept { return patchCableBridge_; }
	const PatchCableBridge& getPatchCableBridge() const noexcept { return patchCableBridge_; }

	/// Thread-safe modulation matrix mutation helpers (safe both when prepared and offline).
	bool pushModCommand(PatchSource from, uint32_t destDescriptor, int32_t amountQ31,
	                    Polarity polarity = Polarity::BIPOLAR, bool setPolarity = false);
	bool deleteModCable(PatchSource from, uint32_t destDescriptor);
	bool clearModForDestination(uint32_t destDescriptor);
	[[nodiscard]] bool canSourcePatchToParam(PatchSource source, uint32_t destDescriptor) const;

	[[nodiscard]] int getActiveVoiceCount() const noexcept {
		return activeVoiceCount_.load(std::memory_order_relaxed);
	}
	[[nodiscard]] float getOutputLevelL() const noexcept { return outLevelL_.load(std::memory_order_relaxed); }
	[[nodiscard]] float getOutputLevelR() const noexcept { return outLevelR_.load(std::memory_order_relaxed); }
	[[nodiscard]] SynthMode getCurrentSynthMode() const noexcept {
		return static_cast<SynthMode>(currentSynthMode_.load(std::memory_order_relaxed));
	}
	[[nodiscard]] float getLfoPhase(int lfoIndex) const noexcept {
		return (lfoIndex >= 0 && lfoIndex < 4) ? lfoPhase_[static_cast<std::size_t>(lfoIndex)].load(std::memory_order_relaxed) : 0.0f;
	}
	[[nodiscard]] float getEnvLevel(int envIndex) const noexcept {
		return (envIndex >= 0 && envIndex < 4) ? envLevel_[static_cast<std::size_t>(envIndex)].load(std::memory_order_relaxed) : 0.0f;
	}
	[[nodiscard]] float getCompressorGrDb() const noexcept { return compGrDb_.load(std::memory_order_relaxed); }
	[[nodiscard]] float getSidechainDuckGain() const noexcept { return sidechainDuckGain_.load(std::memory_order_relaxed); }
	[[nodiscard]] uint16_t getStageActiveMask() const noexcept { return stageActiveMask_.load(std::memory_order_relaxed); }
	[[nodiscard]] int getArpStepIndex() const noexcept { return arpStepIndex_.load(std::memory_order_relaxed); }
	[[nodiscard]] Dx7TelemetryState getDx7Telemetry(int sourceIndex = 0) const noexcept;
	void setDx7EngineMode(int sourceIndex, uint8_t engineMode);
	void setDx7OpMask(int sourceIndex, uint8_t opMask6Bits);
	void setDx7Feedback(int sourceIndex, uint8_t feedback0To7);
	[[nodiscard]] std::string getPatchName() const;
	[[nodiscard]] std::string getFirmwareBadge() const;
	[[nodiscard]] std::vector<std::string> getWarnings() const;
	[[nodiscard]] std::string getLastErrorText() const;

	/// For testing/headless callers without a running message loop: applies pending preset swap immediately if called
	/// when audio is not active.
	void flushPendingPresetForTesting();
	void drainRetiredSnapshotsForUi() { drainRetiredSnapshots(); }

	/// Non-RT accessors for notePattern[16] (persists in <arpeggiator notePattern="..."> XML/state).
	[[nodiscard]] std::array<int8_t, PATTERN_MAX_BUFFER_SIZE> getArpNotePattern() const;
	void setArpNotePattern(const std::array<int8_t, PATTERN_MAX_BUFFER_SIZE>& pattern);

private:
	/// Holds the parameters of the Deluge's sound around the synth (volume, filters, effects), which work inside but which a host doesn't see.
	class Inside final : public juce::AudioProcessor {
	public:
		juce::String const getName() const override { return "DeluQ's sound"; }
		void prepareToPlay(double, int) override {}
		void releaseResources() override {}
		void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override {}
		using juce::AudioProcessor::processBlock;
		double getTailLengthSeconds() const override { return 0; }
		bool acceptsMidi() const override { return false; }
		bool producesMidi() const override { return false; }
		juce::AudioProcessorEditor* createEditor() override { return nullptr; }
		bool hasEditor() const override { return false; }
		int getNumPrograms() override { return 1; }
		int getCurrentProgram() override { return 0; }
		void setCurrentProgram(int) override {}
		juce::String const getProgramName(int) override { return {}; }
		void changeProgramName(int, juce::String const&) override {}
		void getStateInformation(juce::MemoryBlock&) override {}
		void setStateInformation(void const*, int) override {}
	};

	friend struct DeluqTests; // compares the sound that plays with the one that is saved
	Firmware13(const deluq::Controls* controls, juce::AudioProcessor* parameters);
	[[nodiscard]] bool isDeluq() const noexcept { return controls_ != nullptr; }
	Error loadText(std::string_view xml, std::shared_ptr<const EmbeddedAssetArchive> assetArchive, std::string_view patchName,
	               bool silent, const std::function<void(const deluq::Loaded&)>& loaded);
	void playControls();
	[[nodiscard]] static deluq::Loaded whatWasLoaded(ParsedPatchState& snap);
	void writeControls(VstSound& sound, ParamManagerForTimeline& params) const;

	void handleAsyncUpdate() override;
	void timerCallback() override;
	void scheduleSyncPollOnMessageThread();
	bool drainPendingModCommandsOnAudioThread();
	void updateTelemetryAtomics() noexcept;
	void publishDx7TelemetryFromSound() noexcept;
	void applyPendingDx7EditsOnAudioThread() noexcept;
	[[nodiscard]] PatchCableSnapshot buildEffectiveSnapshotLocked() const;
	[[nodiscard]] bool canSourcePatchToParamWithSnapshot(PatchSource source, uint32_t destDescriptor,
	                                                       const PatchCableSnapshot* snapshotOverride) const;

	static void internalChunkCallback(void* userData, std::span<const StereoSample> inAudio,
	                                  std::span<StereoSample> outAudio,
	                                  std::span<const BlockResampler::TimedMidiEvent> chunkEvents);

	[[nodiscard]] bool isArpSyncedToTransport() const noexcept;
	/// Samples at 44.1 kHz from the current beat position to the next 96-PPQN tick, at least 1 and at most one chunk.
	[[nodiscard]] std::size_t samplesToNextTick() const noexcept;
	void processInternalChunk(std::span<StereoSample> outAudio,
	                          std::span<const BlockResampler::TimedMidiEvent> chunkEvents);
	/// The level the reverb comes back at, dipping with the sound's own sidechain.
	int32_t renderReverbSidechain(int32_t sideChainHitPending, std::size_t numSamples);
	void releaseKey(ModelStackWithThreeMainThings* ms, int note);
	void handleMidiEvent(const BlockResampler::TimedMidiEvent& ev, ModelStackWithThreeMainThings* ms);
	void applyPendingPresetOnAudioThread();
	/// Queues the preset for the audio thread, or applies it here when audio is stopped. Caller holds nonRtStateMutex_.
	void handOffPreset(std::unique_ptr<ParsedPatchState> snap);
	void applySnapshotToLiveEngine(ParsedPatchState& snap);
	void drainRetiredSnapshots();
	void initializeDefaultPatchOnAudioState();
	void updateTailLengthEstimate() noexcept;

	static std::unique_ptr<ParsedPatchState> parseXmlToSnapshot(
	    std::string_view xml, std::string_view patchName,
	    std::shared_ptr<const EmbeddedAssetArchive> assetArchive = nullptr);

	const deluq::Controls* const controls_; // none: every synth plays, and nothing fades
	Inside inside_;                         // before apvts_, whose parameters it holds
	juce::AudioProcessorValueTreeState apvts_;
	SynthParamBridge paramBridge_;
	PatchCableBridge patchCableBridge_;
	BlockResampler resampler_;

	// Audio thread
	deluq::Swap swap_;
	bool silent_{false}; // the set's sound is for a synth this version doesn't have: no note is played

	// Live engine state (solely mutated on audio thread once prepared)
	std::unique_ptr<EngineContext> ctx_;
	std::unique_ptr<EmbeddedAudioBank> liveAudioBank_; // MUST be declared BEFORE sound_ so sound_ destructs first
	std::unique_ptr<VstSound> sound_;
	ParamManagerForTimeline paramManager_;

	// Runtime synth state
	bool mpeEnabled_{false};
	float outputTrimDb_{0.0f};
	bool arpBypass_{false};
	bool stutterTrigger_{false};
	bool wasTransportPlaying_{false};
	int64_t lastArpSyncTick_{-1};
	double chunkPpqAccumulator_{0.0};
	uint32_t lastConsumedSideChainHitTime_{0};
	bool hasConsumedSideChainHit_{false};
	SideChain reverbSidechain_; // the firmware's AudioEngine::reverbSidechain

	// Per-channel Sustain Pedal CC64 hold tracker (audio-thread only)
	std::array<bool, 16> sustainPedalDown_{};
	std::array<std::bitset<128>, 16> heldPhysicalNotes_{};
	std::array<std::bitset<128>, 16> sustainedNotes_{};

	// MPE / channel expression state (audio-thread only)
	std::array<std::array<int16_t, 3>, 16> channelMpeValues_{};

	// Lock-free preset swap & non-RT reclamation
	PresetHandoff<ParsedPatchState> presetHandoff_;
	std::mutex nonRtStateMutex_;
	std::mutex stateSnapshotMutex_;
	std::shared_ptr<const EmbeddedAssetArchive> cachedAssetArchive_;
	std::string cachedPatchXml_;
	std::string cachedPatchName_{"Init Patch"};
	std::string cachedFirmwareBadge_{"c1.3.0"};
	std::vector<std::string> cachedWarnings_;
	std::string lastErrorText_;
	std::array<int8_t, PATTERN_MAX_BUFFER_SIZE> liveNotePattern_{};
	std::array<std::atomic<int8_t>, PATTERN_MAX_BUFFER_SIZE> pendingNotePattern_{};
	std::atomic<uint32_t> notePatternPendingSeq_{0};
	uint32_t appliedNotePatternSeq_{0};
	bool notePatternModified_{false};
	uint64_t livePresetGen_{1};
	std::atomic<uint64_t> nonRtPresetGen_{1};
	uint64_t appliedCommandSeq_{0};
	uint64_t nextModCommandSeq_{0};
	bool hasLocalPatchCableEdits_{false};
	PatchCableSnapshot cachedBaseCableSnap_{};
	std::vector<ModCommand> pendingModShadow_;
	std::optional<ModCommand> heldModCommand_; // audio thread: made for a preset that hasn't been taken yet

	// DX7 inspection & edit state (per source 0..1)
	struct Dx7ShadowEdit {
		bool dirtyEngineMode{false};
		bool dirtyOpMask{false};
		bool dirtyFeedback{false};
		uint8_t engineMode{0};
		uint8_t opMask{0x3Fu};
		uint8_t feedback{0};
	};
	std::array<Dx7ShadowEdit, kNumSources> dx7Shadow_{};
	std::array<std::atomic<uint32_t>, kNumSources> dx7PendingPacked_{};
	std::array<std::atomic<uint32_t>, kNumSources> dx7PendingSeq_{};
	std::array<uint32_t, kNumSources> dx7AppliedSeq_{};
	std::array<std::atomic<uint32_t>, kNumSources> dx7TelemetryPacked_{};

	bool pendingWrapperMeta_{false};
	bool pendingMpeEnabled_{false};
	float pendingOutputTrimDb_{0.0f};
	bool pendingArpBypass_{false};
	int pendingReverbModel_{static_cast<int>(deluge::dsp::Reverb::Model::MUTABLE)};
	float pendingReverbRoom_{0.6f};
	float pendingReverbDamp_{0.72f};
	float pendingReverbWidth_{1.0f};
	float pendingReverbHpf_{0.0f};
	float pendingReverbLpf_{1.0f};

	// Telemetry atomics (audio -> UI)
	std::atomic<int> activeVoiceCount_{0};
	std::atomic<int> currentSynthMode_{static_cast<int>(SynthMode::SUBTRACTIVE)};
	std::atomic<float> outLevelL_{0.0f};
	std::atomic<float> outLevelR_{0.0f};
	std::array<std::atomic<float>, 4> lfoPhase_{};
	std::array<std::atomic<float>, 4> envLevel_{};
	std::atomic<float> compGrDb_{0.0f};
	std::atomic<float> sidechainDuckGain_{1.0f};
	std::atomic<uint16_t> stageActiveMask_{0};
	std::atomic<int> arpStepIndex_{-1};
	std::atomic<double> tailLengthSeconds_{0.5};
	std::atomic<bool> isPrepared_{false};

	std::vector<BlockResampler::TimedMidiEvent> midiScratch_;
};

} // namespace deluge::vst
