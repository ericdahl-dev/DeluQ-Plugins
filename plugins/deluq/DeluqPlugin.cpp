#include "DeluqPlugin.h"
#include "modulation/params/param_set.h"
#include "plugins/deluge_synth/SynthProcessor.h"
#include <algorithm>

namespace deluq {
namespace {
constexpr int kFirst = deluge::modulation::params::UNPATCHED_HOSTED_1;
}

Plugin::Plugin(deluge::vst::SynthProcessor& plugin) : knobs(plugin, asked), model(plugin, knobs, asked) {
}

void Plugin::loaded(deluge::vst::ParsedPatchState& sound) {
	auto const& hosted = sound.sound->hosted_;
	auto* const params = sound.paramManager.getUnpatchedParamSet();
	Knobs::Positions positions{};
	for (int i = 0; i < kKnobs; i++) {
		positions[size_t(i)] = params->getValue(kFirst + i);
	}
	loadedSynth_ = int(std::ranges::find(hosted::kEngines, hosted.kind(), &hosted::EngineInfo::kind) - std::begin(hosted::kEngines));
	sound.silent = nextIsSilent;
	knobs.loaded(sound.patchCableGen, positions, asked.load(hosted, positions), nextWhose);
}

void Plugin::write(deluge::vst::VstSound& sound, ParamManagerForTimeline& params) const {
	auto const positions = knobs.positions();
	auto const whose = knobs.whose();
	for (int i = 0; i < kKnobs; i++) {
		params.getUnpatchedParamSet()->params[kFirst + i].setCurrentValueBasicForSetup(positions[size_t(i)]);
	}
	if (std::ranges::count(whose, Who::Window) > 0) { // a record this version couldn't read isn't this sound any more
		sound.hosted_.controlsEdited();
	}
}

} // namespace deluq
