// For tests only, and never shipped: DeluQ's shell and engine with the Deluge's own synths, which DeluQ itself doesn't play yet, and their
// screens. A host sees the whole of the Deluge's sound, not DeluQ's knobs.
#pragma once
#include "plugins/deluq/DeluqShell.h"
#include "plugins/deluq/firmware13/Firmware13.h"

namespace deluge::vst {

class SynthProcessor final : public deluq::Shell {
public:
	SynthProcessor() { begin(std::make_unique<Firmware13>(static_cast<juce::AudioProcessor&>(*this))); }
	~SynthProcessor() override { end(); }

	const juce::String getName() const override { return "DelugeSynth"; }
	juce::AudioProcessorEditor* createEditor() override;
	void getStateInformation(juce::MemoryBlock& state) override { engine().save(state, {}); }
	void setStateInformation(const void* data, int size) override {
		std::string text;
		deluq::Assets assets;
		if (engine().open(data, size, text, assets)) {
			(void)engine().load(text, assets, {}, false, {});
		}
	}

	// What the tests ask of the engine
	Firmware13& firmware() noexcept { return static_cast<Firmware13&>(engine()); }
	const Firmware13& firmware() const noexcept { return static_cast<const Firmware13&>(engine()); }

	Error loadDelugeXmlPreset(std::string_view xml, std::string_view name = {}) {
		return firmware().loadDelugeXmlPreset(xml, name);
	}
	std::string exportDelugeXmlPreset() { return firmware().exportDelugeXmlPreset(); }
	void resetToInitPatch() { firmware().resetToInitPatch(); }
	void drainRetiredSnapshotsForUi() { firmware().drainRetiredSnapshotsForUi(); }
	void flushPendingPresetForTesting() { firmware().flushPendingPresetForTesting(); }
	std::string getPatchName() const { return firmware().getPatchName(); }
	std::string getFirmwareBadge() const { return firmware().getFirmwareBadge(); }
	std::vector<std::string> getWarnings() const { return firmware().getWarnings(); }
	std::string getLastErrorText() const { return firmware().getLastErrorText(); }

	juce::AudioProcessorValueTreeState& getApvts() noexcept { return firmware().getApvts(); }
	SynthParamBridge& getParamBridge() noexcept { return firmware().getParamBridge(); }
	PatchCableBridge& getPatchCableBridge() noexcept { return firmware().getPatchCableBridge(); }
	bool pushModCommand(PatchSource from, uint32_t to, int32_t amountQ31, Polarity polarity = Polarity::BIPOLAR,
	                    bool setPolarity = false) {
		return firmware().pushModCommand(from, to, amountQ31, polarity, setPolarity);
	}
	bool deleteModCable(PatchSource from, uint32_t to) { return firmware().deleteModCable(from, to); }
	bool clearModForDestination(uint32_t to) { return firmware().clearModForDestination(to); }
	bool canSourcePatchToParam(PatchSource source, uint32_t to) const {
		return firmware().canSourcePatchToParam(source, to);
	}
	std::array<int8_t, PATTERN_MAX_BUFFER_SIZE> getArpNotePattern() const { return firmware().getArpNotePattern(); }
	void setArpNotePattern(const std::array<int8_t, PATTERN_MAX_BUFFER_SIZE>& pattern) {
		firmware().setArpNotePattern(pattern);
	}

	int getActiveVoiceCount() const noexcept { return firmware().getActiveVoiceCount(); }
	float getLfoPhase(int index) const noexcept { return firmware().getLfoPhase(index); }
	float getEnvLevel(int index) const noexcept { return firmware().getEnvLevel(index); }
	float getCompressorGrDb() const noexcept { return firmware().getCompressorGrDb(); }
	float getSidechainDuckGain() const noexcept { return firmware().getSidechainDuckGain(); }
	uint16_t getStageActiveMask() const noexcept { return firmware().getStageActiveMask(); }
	int getArpStepIndex() const noexcept { return firmware().getArpStepIndex(); }
	Dx7TelemetryState getDx7Telemetry(int source = 0) const noexcept { return firmware().getDx7Telemetry(source); }
	void setDx7EngineMode(int source, uint8_t mode) { firmware().setDx7EngineMode(source, mode); }
	void setDx7OpMask(int source, uint8_t mask) { firmware().setDx7OpMask(source, mask); }
	void setDx7Feedback(int source, uint8_t feedback) { firmware().setDx7Feedback(source, feedback); }
};

} // namespace deluge::vst
