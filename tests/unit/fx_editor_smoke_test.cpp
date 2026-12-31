#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "common/param_bridge.h"
#include "common/ui/deluge_theme.h"
#include "plugins/deluge_fx/FxEditor.h"
#include "plugins/deluge_fx/FxProcessor.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <juce_events/juce_events.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <set>
#include <string>
#include <vector>

namespace {

void assertVisibleChildBoundsInvariant(juce::Component& root, const juce::Component* topEditor) {
	for (int i = 0; i < root.getNumChildComponents(); ++i) {
		auto* child = root.getChildComponent(i);
		if (child == nullptr || !child->isVisible()) {
			continue;
		}
		if (auto* vp = dynamic_cast<juce::Viewport*>(child)) {
			REQUIRE(vp->getWidth() > 0);
			REQUIRE(vp->getHeight() > 0);
			if (auto* viewed = vp->getViewedComponent()) {
				REQUIRE(viewed->getWidth() > 0);
				REQUIRE(viewed->getHeight() > 0);
				assertVisibleChildBoundsInvariant(*viewed, viewed);
			}
			continue;
		}
		if (dynamic_cast<juce::ScrollBar*>(child) != nullptr) {
			continue;
		}
		const auto b = child->getBounds();
		INFO("comp=" << child->getName() << " x=" << b.getX() << " y=" << b.getY()
		             << " w=" << b.getWidth() << " h=" << b.getHeight()
		             << " parent=" << root.getWidth() << "x" << root.getHeight());
		REQUIRE(b.getWidth() > 0);
		REQUIRE(b.getHeight() > 0);
		if (topEditor != nullptr && &root != topEditor) {
			REQUIRE(b.getX() >= 0);
			REQUIRE(b.getY() >= 0);
			REQUIRE(b.getRight() <= root.getWidth());
			REQUIRE(b.getBottom() <= root.getHeight());
		}
		assertVisibleChildBoundsInvariant(*child, topEditor);
	}
}

juce::Image paintEditorOffscreen(deluge::vst::FxEditor& editor, int width, int height) {
	editor.setSize(width, height);
	editor.resized();
	juce::Image img(juce::Image::ARGB, width, height, true);
	juce::Graphics g(img);
	editor.paintEntireComponent(g, false);
	return img;
}

void setParamDenorm(deluge::vst::FxProcessor& proc, const char* id, float val) {
	auto* p = proc.getApvts().getParameter(id);
	REQUIRE(p != nullptr);
	p->setValueNotifyingHost(p->convertTo0to1(val));
}

void setParamNorm(deluge::vst::FxProcessor& proc, const char* id, float norm) {
	auto* p = proc.getApvts().getParameter(id);
	REQUIRE(p != nullptr);
	p->setValueNotifyingHost(std::clamp(norm, 0.0f, 1.0f));
}

} // namespace

TEST_CASE("FxEditorSmokeTest: 2x5 10-stage rack, 56/56 UI param coverage, bounds invariants, LEDs, ASan teardown",
          "[ws5][gui]") {
	juce::ScopedJuceInitialiser_GUI juceInit;
	using namespace deluge::vst;

	auto proc = std::make_unique<FxProcessor>();
	proc->prepareToPlay(44100.0, 64);

	std::unique_ptr<juce::AudioProcessorEditor> editor(proc->createEditor());
	REQUIRE(editor != nullptr);

	auto* fxEditor = dynamic_cast<FxEditor*>(editor.get());
	REQUIRE(fxEditor != nullptr);
	auto& rack = fxEditor->getRackViewForTesting();

	// 1. Exact 56/56 UI-exposed APVTS parameter coverage across Header + FxRackView
	//    (with 2 backward-compatible wrapper params hidden in APVTS)
	{
		const auto& allDescs = FxParamBridge::getParamDescriptors();
		REQUIRE(allDescs.size() == 58);

		const std::array<const char*, 2> kHiddenWrapperParams = {
		    "comp_bypass", "sidechain_midi_trig",
		};
		for (const char* hiddenId : kHiddenWrapperParams) {
			REQUIRE(proc->getApvts().getParameter(hiddenId) != nullptr);
		}

		const auto boundIds = fxEditor->collectUiBoundParamIds();
		const auto rackIds = rack.collectUiBoundParamIds();
		REQUIRE(rackIds.size() == 54);
		REQUIRE(boundIds.size() == 56);

		std::set<std::string> boundSet(boundIds.begin(), boundIds.end());
		REQUIRE(boundSet.size() == 56);
		for (const char* hiddenId : kHiddenWrapperParams) {
			REQUIRE_FALSE(boundSet.contains(hiddenId));
		}

		for (const auto& d : allDescs) {
			const std::string id(d.id);
			const bool isHidden = std::any_of(kHiddenWrapperParams.begin(), kHiddenWrapperParams.end(),
			                                  [&id](const char* h) { return id == h; });
			if (isHidden) {
				REQUIRE_FALSE(boundSet.contains(id));
			}
			else {
				REQUIRE(boundSet.contains(id));
			}
		}
	}

	// 2. Offscreen paintEntireComponent() + recursive child-bounds invariants + permanent walnut cheeks
	//    across 660x400, 700x440, 900x560, and 1080x640
	const std::array<std::pair<int, int>, 4> kSizes = {{
	    {660, 400},
	    {700, 440},
	    {900, 560},
	    {1080, 640},
	}};
	for (const auto& [w, h] : kSizes) {
		INFO("FxEditor size=" << w << "x" << h);
		const auto img = paintEditorOffscreen(*fxEditor, w, h);
		REQUIRE(img.isValid());
		assertVisibleChildBoundsInvariant(*fxEditor, fxEditor);
		REQUIRE(img.getPixelAt(4, h / 2) != ui::Theme::colour(ui::Theme::kBgChassis));
		REQUIRE(img.getPixelAt(w - 5, h / 2) != ui::Theme::colour(ui::Theme::kBgChassis));
	}

	// 3. Toggle/adjust controls across all 10 stages and verify telemetry, separated visualizers & momentary HOLD
	{
		// Baseline: neutral state -> stageActiveMask == 0, compressor disabled cleanly when comp_thresh == 0
		juce::AudioBuffer<float> audio(2, 64);
		juce::MidiBuffer empty;
		for (int i = 0; i < 64; ++i) {
			audio.setSample(0, i, 0.35f * std::sin(0.12f * static_cast<float>(i)));
			audio.setSample(1, i, 0.35f * std::sin(0.12f * static_cast<float>(i)));
		}
		proc->processBlock(audio, empty);
		fxEditor->refreshForTesting();
		REQUIRE(proc->getStageActiveMask() == 0u);
		REQUIRE(rack.getLastStageActiveMask() == 0u);
		REQUIRE(rack.getCompMeter().getMode() == ui::CompScMeter::Mode::Compressor);
		REQUIRE(rack.getSidechainMeter().getMode() == ui::CompScMeter::Mode::Sidechain);
		REQUIRE(rack.getCompMeter().getParams().compThresh01 == Catch::Approx(0.0f));

		// Drive header POST LEVEL & PAN + all 10 stages
		setParamNorm(*proc, "fx_volume", 0.72f);
		setParamDenorm(*proc, "fx_pan", -0.25f);

		setParamNorm(*proc, "lpf_freq", 0.35f);          // Stage 1: Dual Filter
		setParamNorm(*proc, "wavefold", 0.30f);          // Stage 2: Drive & Fold
		setParamNorm(*proc, "srr", 0.40f);               // Stage 3: Lo-Fi Crush
		setParamDenorm(*proc, "modfx_type", 4.0f);       // Stage 4: Mod FX / Grain
		setParamDenorm(*proc, "bass", 0.45f);            // Stage 5: 2-Band EQ
		setParamNorm(*proc, "delay_amount", 0.40f);      // Stage 6: Delay
		setParamDenorm(*proc, "delay_pingpong", 1.0f);
		setParamDenorm(*proc, "delay_analog", 1.0f);
		setParamDenorm(*proc, "stutter_quantized", 0.0f); // Stage 7: Stutter
		setParamDenorm(*proc, "stutter_reverse", 1.0f);
		setParamDenorm(*proc, "stutter_pingpong", 1.0f);
		setParamNorm(*proc, "reverb_amount", 0.35f);     // Stage 8: Reverb
		setParamNorm(*proc, "comp_thresh", 0.65f);       // Stage 9: Compressor
		setParamNorm(*proc, "comp_ratio", 0.80f);
		setParamNorm(*proc, "sidechain_duck", 0.75f);    // Stage 10: Sidechain Duck
		setParamDenorm(*proc, "sidechain_sync", 4.0f);
		setParamDenorm(*proc, "sidechain_sync_type", 1.0f);

		// Momentary stutter_trig HOLD press & focusLost release safety
		auto& holdPad = rack.getStutterHoldPad();
		const juce::MouseEvent holdDown(juce::Desktop::getInstance().getMainMouseSource(),
		                                juce::Point<float>(holdPad.getWidth() * 0.5f, holdPad.getHeight() * 0.5f),
		                                juce::ModifierKeys(), 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, &holdPad, &holdPad,
		                                juce::Time::getCurrentTime(),
		                                juce::Point<float>(holdPad.getWidth() * 0.5f, holdPad.getHeight() * 0.5f),
		                                juce::Time::getCurrentTime(), 1, false);
		holdPad.mouseDown(holdDown);
		REQUIRE(proc->getApvts().getRawParameterValue("stutter_trig")->load() >= 0.5f);

		// Render audio while stutter HOLD is active (plus MIDI note-on for sidechain ducking)
		// Enable hidden MIDI trigger only via APVTS to test sidechainDuckGain telemetry independently of host playhead
		setParamDenorm(*proc, "sidechain_midi_trig", 1.0f);
		juce::MidiBuffer scMidi;
		scMidi.addEvent(juce::MidiMessage::noteOn(1, 36, static_cast<uint8_t>(127)), 0);
		for (int b = 0; b < 8; ++b) {
			for (int i = 0; i < 64; ++i) {
				audio.setSample(0, i, 0.65f * std::sin(0.14f * static_cast<float>(b * 64 + i)));
				audio.setSample(1, i, 0.65f * std::sin(0.14f * static_cast<float>(b * 64 + i)));
			}
			proc->processBlock(audio, b == 0 ? scMidi : empty);
		}
		fxEditor->refreshForTesting();

		REQUIRE(proc->getStageActiveMask() == 0x03FFu);
		REQUIRE(rack.getLastStageActiveMask() == 0x03FFu);
		REQUIRE(proc->getCompressorGrDb() > 0.1f);
		REQUIRE(proc->getSidechainDuckGain() < 1.0f);
		REQUIRE(rack.getCompMeter().getParams().compGrDb == Catch::Approx(proc->getCompressorGrDb()));
		REQUIRE(rack.getSidechainMeter().getParams().sidechainDuckGain == Catch::Approx(proc->getSidechainDuckGain()));

		// Verify focusLost releases momentary HOLD cleanly so it never sticks
		holdPad.focusLost(juce::Component::focusChangedDirectly);
		REQUIRE(proc->getApvts().getRawParameterValue("stutter_trig")->load() < 0.5f);

		// Also verify normal mouseUp release after re-pressing
		holdPad.mouseDown(holdDown);
		REQUIRE(proc->getApvts().getRawParameterValue("stutter_trig")->load() >= 0.5f);
		holdPad.mouseUp(holdDown);
		REQUIRE(proc->getApvts().getRawParameterValue("stutter_trig")->load() < 0.5f);

		// Setting comp_thresh == 0 disables compressor cleanly
		setParamNorm(*proc, "comp_thresh", 0.0f);
		proc->processBlock(audio, empty);
		fxEditor->refreshForTesting();
		REQUIRE((proc->getStageActiveMask() & (1u << 8)) == 0u);
		REQUIRE(proc->getCompressorGrDb() == Catch::Approx(0.0f));
	}

	proc->flushPendingPresetForTesting();
	fxEditor->refreshForTesting();
	(void)paintEditorOffscreen(*fxEditor, 1080, 640);

	// Strict editor-before-processor destruction under ASan
	editor.reset();
	proc->releaseResources();
	proc.reset();
}

TEST_CASE("FxEditorTest: the display tells a refused file from a loaded one and names the knob it shows",
          "[gui][fx_window]") {
	juce::ScopedJuceInitialiser_GUI juceInit;
	using namespace deluge::vst;

	auto proc = std::make_unique<FxProcessor>();
	proc->prepareToPlay(44100.0, 64);
	std::unique_ptr<juce::AudioProcessorEditor> editor(proc->createEditor());
	auto* fxEditor = dynamic_cast<FxEditor*>(editor.get());
	REQUIRE(fxEditor != nullptr);
	auto expireReadout = [&] {
		for (int i = 0; i < 20; ++i) {
			fxEditor->refreshForTesting();
		}
	};

	expireReadout();
	REQUIRE(fxEditor->getReadoutNameForTesting() == "HOST BPM");

	setParamNorm(*proc, "wavefold", 0.42f);
	REQUIRE(fxEditor->getReadoutNameForTesting() == "WAVEFOLD");
	REQUIRE(fxEditor->getReadoutForTesting() == "042");
	setParamNorm(*proc, "fx_volume", 0.3f);
	REQUIRE(fxEditor->getReadoutNameForTesting() == "POST LEVEL");
	expireReadout();
	REQUIRE(fxEditor->getReadoutNameForTesting() == "HOST BPM");

	const std::string before = proc->exportDelugeFxXmlPreset();
	for (const char* refused : {"", "<delugeFxPreset", "<sound></sound>", "not xml"}) {
		INFO(refused);
		fxEditor->loadXmlString(refused);
		REQUIRE(fxEditor->getReadoutForTesting() == " ERR");
		REQUIRE(fxEditor->getReadoutNameForTesting() == "PRESET");
		REQUIRE(proc->exportDelugeFxXmlPreset() == before);
		expireReadout();
	}

	// The knobs that move to the new preset must not write over LOAD
	const auto wavefoldAt = before.find("wavefold=\"");
	REQUIRE(wavefoldAt != std::string::npos);
	std::string other = before;
	other.replace(wavefoldAt + 10, other.find('"', wavefoldAt + 10) - wavefoldAt - 10, "0.9");
	fxEditor->loadXmlString(other);
	proc->flushPendingPresetForTesting();
	fxEditor->refreshForTesting();
	REQUIRE(proc->getApvts().getRawParameterValue("wavefold")->load() == Catch::Approx(0.9f).margin(0.01));
	REQUIRE(fxEditor->getReadoutForTesting() == "LOAD");
	REQUIRE(fxEditor->getReadoutNameForTesting() == "PRESET");
}

TEST_CASE("FxEditorTest: Reset Neutral asks once, then resets every control", "[gui][fx_window]") {
	juce::ScopedJuceInitialiser_GUI juceInit;
	using namespace deluge::vst;

	auto proc = std::make_unique<FxProcessor>();
	proc->prepareToPlay(44100.0, 64);
	std::unique_ptr<juce::AudioProcessorEditor> editor(proc->createEditor());
	auto* fxEditor = dynamic_cast<FxEditor*>(editor.get());
	REQUIRE(fxEditor != nullptr);
	auto& reset = fxEditor->getRackViewForTesting().getResetButton();

	auto value = [&](const char* id) { return proc->getApvts().getRawParameterValue(id)->load(); };
	setParamNorm(*proc, "wavefold", 0.42f);
	setParamDenorm(*proc, "input_trim", -6.0f);
	setParamDenorm(*proc, "output_trim", 3.0f);
	setParamNorm(*proc, "dry_wet", 0.25f);
	setParamDenorm(*proc, "master_bypass", 1.0f);

	reset.onClick();
	REQUIRE(reset.getButtonText() == "Sure?");
	fxEditor->refreshForTesting();
	REQUIRE(value("wavefold") == Catch::Approx(0.42f).margin(0.01));

	for (int i = 0; i < 59; ++i) {
		fxEditor->refreshForTesting();
	}
	REQUIRE(reset.getButtonText() == "Reset Neutral");
	reset.onClick();
	REQUIRE(reset.getButtonText() == "Sure?");

	reset.onClick();
	proc->flushPendingPresetForTesting();
	REQUIRE(reset.getButtonText() == "Reset Neutral");
	REQUIRE(fxEditor->getReadoutForTesting() == "INIT");
	REQUIRE(value("wavefold") == Catch::Approx(0.0f).margin(0.01));
	REQUIRE(value("input_trim") == Catch::Approx(0.0f).margin(0.01));
	REQUIRE(value("output_trim") == Catch::Approx(0.0f).margin(0.01));
	REQUIRE(value("dry_wet") == Catch::Approx(1.0f));
	REQUIRE(value("master_bypass") < 0.5f);
}

TEST_CASE("FxEditorTest: a double-click returns a control to its default", "[gui][fx_window]") {
	juce::ScopedJuceInitialiser_GUI juceInit;
	using namespace deluge::vst;

	auto proc = std::make_unique<FxProcessor>();
	proc->prepareToPlay(44100.0, 64);
	std::unique_ptr<juce::AudioProcessorEditor> editor(proc->createEditor());
	auto* fxEditor = dynamic_cast<FxEditor*>(editor.get());
	REQUIRE(fxEditor != nullptr);
	auto doubleClick = [](juce::Slider& slider) {
		const auto now = juce::Time::getCurrentTime();
		const juce::Point<float> at(5.0f, 5.0f);
		slider.mouseDoubleClick(juce::MouseEvent(juce::Desktop::getInstance().getMainMouseSource(), at,
		                                         juce::ModifierKeys(), 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, &slider, &slider,
		                                         now, at, now, 2, false));
	};

	auto& rack = fxEditor->getRackViewForTesting();
	const auto lpfDefault = proc->getApvts().getParameter("lpf_freq")->getDefaultValue();
	setParamNorm(*proc, "lpf_freq", 0.35f);
	doubleClick(rack.getLpfFreqKnob().slider());
	REQUIRE(proc->getApvts().getParameter("lpf_freq")->getValue() == Catch::Approx(lpfDefault));

	setParamDenorm(*proc, "input_trim", -6.0f);
	REQUIRE(rack.getInputTrimSlider().getTextFromValue(-6.0) == "INPUT -6.0 dB");
	doubleClick(rack.getInputTrimSlider());
	REQUIRE(proc->getApvts().getRawParameterValue("input_trim")->load() == Catch::Approx(0.0f).margin(0.001));
}

TEST_CASE("FxEditorTest: a double-click on OUTPUT does not jump the value first", "[gui][fx_window]") {
	juce::ScopedJuceInitialiser_GUI juceInit;
	using namespace deluge::vst;

	auto proc = std::make_unique<FxProcessor>();
	proc->prepareToPlay(44100.0, 64);
	std::unique_ptr<juce::AudioProcessorEditor> editor(proc->createEditor());
	auto* fxEditor = dynamic_cast<FxEditor*>(editor.get());
	REQUIRE(fxEditor != nullptr);

	auto& slider = fxEditor->getRackViewForTesting().getOutputTrimSlider();
	REQUIRE(slider.getWidth() > 0);
	setParamDenorm(*proc, "output_trim", -6.0f);

	auto* param = proc->getApvts().getParameter("output_trim");
	REQUIRE(param != nullptr);
	struct Listener final : juce::AudioProcessorParameter::Listener {
		explicit Listener(juce::RangedAudioParameter& p) : param(p) {}
		void parameterValueChanged(int, float newValue) override {
			sawAboveZero = sawAboveZero || param.convertFrom0to1(newValue) > 0.0f;
		}
		void parameterGestureChanged(int, bool) override {}
		juce::RangedAudioParameter& param;
		bool sawAboveZero{false};
	} listener(*static_cast<juce::RangedAudioParameter*>(param));
	param->addListener(&listener);

	const auto now = juce::Time::getCurrentTime();
	const juce::Point<float> at(static_cast<float>(slider.getWidth() - 2),
	                            static_cast<float>(slider.getHeight()) * 0.5f);
	auto event = [&](int clicks) {
		return juce::MouseEvent(juce::Desktop::getInstance().getMainMouseSource(), at, juce::ModifierKeys(), 0.0f, 0.0f,
		                        0.0f, 0.0f, 0.0f, &slider, &slider, now, at, now, clicks, false);
	};
	slider.mouseDown(event(1));
	slider.mouseUp(event(1));
	slider.mouseDown(event(2));
	slider.mouseDoubleClick(event(2));
	slider.mouseUp(event(2));

	param->removeListener(&listener);
	REQUIRE_FALSE(listener.sawAboveZero);
	REQUIRE(proc->getApvts().getRawParameterValue("output_trim")->load() == Catch::Approx(0.0f).margin(0.001));

	// A drag moves the bar's end as far as the pointer: a quarter of the width is a quarter of the range
	const float start = param->getValue();
	const auto dragged = at.translated(-0.25f * static_cast<float>(slider.getWidth()), 0.0f);
	slider.mouseDown(event(1));
	slider.mouseDrag(juce::MouseEvent(juce::Desktop::getInstance().getMainMouseSource(), dragged, juce::ModifierKeys(),
	                                  0.0f, 0.0f, 0.0f, 0.0f, 0.0f, &slider, &slider, now, at, now, 1, true));
	slider.mouseUp(event(1));
	REQUIRE(param->getValue() == Catch::Approx(start - 0.25f).margin(0.01));
}

TEST_CASE("FxEditorTest: closing the editor ends an OUTPUT drag gesture", "[gui][fx_window]") {
	juce::ScopedJuceInitialiser_GUI juceInit;
	using namespace deluge::vst;

	auto proc = std::make_unique<FxProcessor>();
	proc->prepareToPlay(44100.0, 64);
	auto* param = proc->getApvts().getParameter("output_trim");
	REQUIRE(param != nullptr);

	struct Listener final : juce::AudioProcessorParameter::Listener {
		void parameterValueChanged(int, float) override {}
		void parameterGestureChanged(int, bool starting) override {
			if (starting) {
				++begins;
			}
			else {
				++ends;
			}
		}
		int begins{0};
		int ends{0};
	} listener;
	param->addListener(&listener);

	std::unique_ptr<juce::AudioProcessorEditor> editor(proc->createEditor());
	auto* fxEditor = dynamic_cast<FxEditor*>(editor.get());
	REQUIRE(fxEditor != nullptr);
	auto& slider = fxEditor->getRackViewForTesting().getOutputTrimSlider();
	REQUIRE(slider.getWidth() > 0);

	const auto now = juce::Time::getCurrentTime();
	const juce::Point<float> at(static_cast<float>(slider.getWidth()) * 0.5f,
	                            static_cast<float>(slider.getHeight()) * 0.5f);
	const juce::MouseEvent down(juce::Desktop::getInstance().getMainMouseSource(), at, juce::ModifierKeys(), 0.0f, 0.0f,
	                            0.0f, 0.0f, 0.0f, &slider, &slider, now, at, now, 1, false);
	slider.mouseDown(down);
	slider.mouseDrag(down);
	REQUIRE(listener.begins == 1);
	REQUIRE(listener.ends == 0);

	editor.reset();
	param->removeListener(&listener);
	REQUIRE(listener.begins == listener.ends);
}
