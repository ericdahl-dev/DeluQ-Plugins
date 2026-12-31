#include "plugins/deluge_fx/FxProcessor.h"
#include "random_session.h"
#include <catch2/catch_test_macros.hpp>

using deluge::vst::FxProcessor;

TEST_CASE("FxRandomTest: a wild session ends in silence and saves what it plays", "[ws5][fx][random]") {
	juce::ScopedJuceInitialiser_GUI const juceIsUp;
	const int steps = random_session::fromEnvironment("DELUGE_VST_RANDOM_STEPS", 300);
	const int first = random_session::fromEnvironment("DELUGE_VST_RANDOM_SEED", 1);
	const auto preset = random_session::fixture("fx_grain_mutable.xml");
	for (int seed = first; seed < first + 3; ++seed) {
		INFO("DELUGE_VST_RANDOM_SEED=" << seed << " DELUGE_VST_RANDOM_STEPS=" << steps);
		random_session::Dice dice{std::mt19937(static_cast<uint32_t>(seed))};
		FxProcessor plugin;
		random_session::Audio audio(plugin, static_cast<uint32_t>(seed) + 1000u);
		deluge::vst::resetRtAllocViolationCounts();
		random_session::run(plugin, audio, dice, steps, [&](random_session::Dice& d) {
			if (d(3) == 0) {
				plugin.resetToNeutral();
			}
			else {
				(void)plugin.loadDelugeFxXmlPreset(preset);
			}
		});
		CHECK(audio.badSamples == 0);
		CHECK(deluge::vst::getRtAllocViolationCount() == 0);
		CHECK(deluge::vst::getRtDeallocViolationCount() == 0);
		random_session::checkReopens(plugin, [](const juce::String&) { return true; });

		plugin.resetToNeutral();
		plugin.flushPendingPresetForTesting();
		(void)audio.listen(30.0);
		CHECK(audio.listen(0.5) < 0.0001f);
		plugin.releaseResources();
	}
}
