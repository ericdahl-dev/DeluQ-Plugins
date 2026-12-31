#include "plugins/deluge_synth/SynthProcessor.h"
#include "random_session.h"
#include <catch2/catch_test_macros.hpp>

using deluge::vst::SynthProcessor;

TEST_CASE("SynthRandomTest: a wild session leaves no note hanging and saves what it plays", "[ws4][random]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	const int steps = random_session::fromEnvironment("DELUGE_VST_RANDOM_STEPS", 300);
	const int first = random_session::fromEnvironment("DELUGE_VST_RANDOM_SEED", 1);
	const std::array<std::string, 5> presets{
	    random_session::fixture("dx7_epiano.xml"), random_session::fixture("fm_bass.xml"),
	    random_session::fixture("missing_sample_patch.xml"), random_session::fixture("ringmod_bell.xml"),
	    random_session::fixture("va_subtractive_lead.xml")};
	for (int seed = first; seed < first + 3; ++seed) {
		INFO("DELUGE_VST_RANDOM_SEED=" << seed << " DELUGE_VST_RANDOM_STEPS=" << steps);
		random_session::Dice dice{std::mt19937(static_cast<uint32_t>(seed))};
		SynthProcessor plugin;
		random_session::Audio audio(plugin, static_cast<uint32_t>(seed) + 1000u);
		deluge::vst::resetRtAllocViolationCounts();
		random_session::run(plugin, audio, dice, steps, [&](random_session::Dice& d) {
			ParamDescriptor to{};
			to.setToHaveParamOnly(d(deluge::modulation::params::kNumParams));
			const auto from = static_cast<PatchSource>(d(kNumPatchSources));
			switch (d(8)) {
			case 0:
			case 1:
				(void)plugin.loadDelugeXmlPreset(presets[static_cast<std::size_t>(d(5))], "Random");
				break;
			case 2:
				plugin.resetToInitPatch();
				break;
			case 3:
				(void)plugin.deleteModCable(from, to.data);
				break;
			case 4:
				(void)plugin.clearModForDestination(to.data);
				break;
			case 5: {
				auto pattern = plugin.getArpNotePattern();
				pattern[static_cast<std::size_t>(d(static_cast<int>(pattern.size())))] = static_cast<int8_t>(d(8));
				plugin.setArpNotePattern(pattern);
				break;
			}
			default:
				if (plugin.canSourcePatchToParam(from, to.data)) {
					(void)plugin.pushModCommand(from, to.data, (d(2001) - 1000) * 1073741);
				}
			}
		});
		CHECK(audio.badSamples == 0);
		CHECK(deluge::vst::getRtAllocViolationCount() == 0);
		CHECK(deluge::vst::getRtDeallocViolationCount() == 0);
		random_session::checkReopens(plugin, [&plugin](const juce::String& id) {
			const auto choice = [&plugin](const char* of) {
				return static_cast<int>(plugin.getApvts().getRawParameterValue(of)->load());
			};
			const bool isFm = choice("synth_mode") == static_cast<int>(SynthMode::FM);
			for (const char* osc : {"osc1", "osc2"}) {
				// A wavetable, sample or DX7 patch can't be chosen unless one is loaded, and FM has sines only
				const bool isLoaded = choice((std::string(osc) + "_type").c_str()) >= 6;
				if (id.startsWith(osc) && ((isFm && id.endsWith("_type")) || (isLoaded && !isFm))) {
					return false;
				}
			}
			return isFm || id != "mod2_to_mod1";
		});

		// A long release isn't a hanging note
		for (const char* id : {"env1_release", "env2_release", "env3_release", "env4_release"}) {
			plugin.getApvts().getParameter(id)->setValueNotifyingHost(0.0f);
		}
		audio.letGo();
		(void)audio.listen(30.0);
		CHECK(plugin.getActiveVoiceCount() == 0);
		plugin.releaseResources();
	}
}
