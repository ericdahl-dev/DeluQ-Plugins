#include "DeluqPlugin.h"
#include "DeluqEditor.h"
#include "DeluqPresetList.h"

namespace deluq {

Plugin::Plugin() : knobs(*this, asked), model(*this, knobs, asked) {
	begin(makeEngine(knobs));
	model.choosePreset(firstOf(0));
}
Plugin::~Plugin() {
	end();
}

Read Plugin::play(std::string_view xml, Assets const& assets, std::string_view name, Whose const& whose, bool silent) {
	return engine().load(xml, assets, name, silent, [&](Loaded const& sound) {
		loadedSynth_ = sound.synth;
		knobs.loaded(sound.sound, sound.positions, asked.load(sound), whose);
	});
}

void Plugin::getStateInformation(juce::MemoryBlock& state) {
	if (model.saveAsItCame(state)) {
		return;
	}
	auto const whole = model.whole();
	engine().save(state, model.windowAttribute());
}

void Plugin::setStateInformation(void const* data, int size) {
	std::string text;
	Assets assets;
	if (engine().open(data, size, text, assets)) {
		model.hostLoads(text, std::move(assets), juce::MemoryBlock(data, size_t(size)));
	}
}

juce::AudioProcessorEditor* Plugin::createEditor() {
	return new DeluqEditor(*this);
}

} // namespace deluq

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() {
	return new deluq::Plugin();
}
