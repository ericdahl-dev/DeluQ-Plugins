#include "plugins/deluq/deluge_screens/SoundPage.h"
#include "plugins/deluq/deluge_screens/ui/deluge_theme.h"
#include <algorithm>
#include <cmath>

namespace deluge::vst {
namespace {
namespace Theme = ui::Theme;
constexpr char const* kIds[SoundPage::kParts] = {"lpfMode",   "lpfFrequency", "lpfResonance", "env1Attack",
                                                 "env1Decay", "env1Sustain",  "env1Release",  "volumePostFX"};
constexpr double kWhole = 4294967295.0; // from an int32's least to its most

double placeOf(int32_t value) {
	return (double(value) + 2147483648.0) / kWhole;
}
int32_t valueAt(double place) {
	return int32_t(std::llround(std::clamp(place, 0.0, 1.0) * kWhole) - 2147483648LL);
}
// As the engine's choices count them: the Deluge's menu
ui::CurveMode curveOf(int mode) {
	using ui::CurveMode;
	constexpr ui::names::Mode kModes[] = {CurveMode::TRANSISTOR_12DB, CurveMode::TRANSISTOR_24DB, CurveMode::TRANSISTOR_24DB_DRIVE, CurveMode::LPG,
	                                      CurveMode::SVF_BAND,        CurveMode::SVF_NOTCH,       CurveMode::OFF};
	return kModes[size_t(std::clamp(mode, 0, int(std::size(kModes)) - 1))];
}
constexpr int kEdge = 12, kHeader = 34, kFilter = 250, kEnvelope = 276;
} // namespace

SoundPage::SoundPage(deluq::Engine& engine) : engine_(engine) {
	setLookAndFeel(&look_);
	auto const settings = engine.settings();
	for (size_t i = 0; i < kParts; i++) {
		setting_[i] = int(std::ranges::find(settings, kIds[i], &deluq::Setting::id) - settings.begin());
	}
	bool const isThere = setting_[kMode] < int(settings.size());
	for (int i = 0; isThere && i < settings[size_t(setting_[kMode])].choices; i++) {
		mode_.addItem(engine.settingText(setting_[kMode], i), i + 1);
	}
	mode_.onChange = [this] { turn(kMode, mode_.getSelectedItemIndex()); };
	addAndMakeVisible(mode_);
	for (int part = kFrequency; part < kParts; part++) {
		auto const& setting = size_t(setting_[size_t(part)]) < settings.size() ? settings[size_t(setting_[size_t(part)])] : deluq::Setting{};
		auto& knob = knobs_[size_t(part - kFrequency)];
		knob = std::make_unique<ui::DelugeKnob>(setting.name, setting.bipolar);
		auto& slider = knob->slider();
		slider.setRange(0, 1);
		slider.textFromValueFunction = [this, part](double at) {
			return juce::String(engine_.settingText(setting_[size_t(part)], valueAt(at)));
		};
		slider.valueFromTextFunction = [](juce::String const& text) { return text.getDoubleValue() / 50; };
		slider.onValueChange = [this, part, &slider] { turn(Part(part), valueAt(slider.getValue())); };
		addAndMakeVisible(*knob);
	}
	curve_.onLpfFreqChange = [this](float at) { turn(kFrequency, valueAt(at)); };
	addAndMakeVisible(curve_);
	envelope_.onAdsrChanged = [this](float attack, float decay, float sustain, float release) {
		// It says all four, whichever moved
		float const wanted[] = {attack, decay, sustain, release}, had[] = {held_.attack01, held_.decay01, held_.sustain01, held_.release01};
		for (int i = 0; i < 4; i++) {
			if (wanted[i] != had[i]) {
				turn(Part(kAttack + i), valueAt(wanted[i]));
			}
		}
	};
	addAndMakeVisible(envelope_);
	setSize(kWidth, kHeight);
	show();
	startTimerHz(10);
}

SoundPage::~SoundPage() {
	setLookAndFeel(nullptr);
}

float SoundPage::place(Part part) const {
	return float(placeOf(engine_.setting(setting_[size_t(part)])));
}

void SoundPage::turn(Part part, int32_t value) {
	engine_.set(setting_[size_t(part)], value);
	show();
}

void SoundPage::look() {
	if (engine_.settingsVersion() != shown_) {
		show();
	}
}

void SoundPage::show() {
	shown_ = engine_.settingsVersion();
	int const mode = engine_.setting(setting_[kMode]);
	mode_.setSelectedItemIndex(mode, juce::dontSendNotification);
	for (int part = kFrequency; part < kParts; part++) {
		auto& slider = knob(Part(part)).slider();
		slider.setValue(placeOf(engine_.setting(setting_[size_t(part)])), juce::dontSendNotification);
		slider.updateText();
	}
	auto curve = curve_.getParams();
	curve.lpfMode = curveOf(mode);
	curve.hpfMode = ui::CurveMode::OFF;
	curve.lpfFreq01 = place(kFrequency);
	curve.lpfRes01 = place(kResonance);
	curve_.setParams(curve);
	envelope_.setParams({place(kAttack), place(kDecay), place(kSustain), place(kRelease)});
	held_ = envelope_.getParams();
}

void SoundPage::paint(juce::Graphics& g) {
	g.fillAll(Theme::colour(Theme::kBgChassis));
	g.setColour(Theme::colour(Theme::kTextPrimary));
	g.setFont(Theme::makeFont(13, true));
	g.drawText("DELUGE SYNTH, FOR TESTS", getLocalBounds().removeFromTop(kHeader).reduced(kEdge, 0), juce::Justification::centredLeft);
	auto boxes = getLocalBounds().withTrimmedTop(kHeader).reduced(kEdge, 0).withTrimmedBottom(kEdge).toFloat();
	Theme::drawSilkscreenModuleBox(g, boxes.removeFromLeft(kFilter), "Filter");
	boxes.removeFromLeft(kEdge);
	Theme::drawSilkscreenModuleBox(g, boxes.removeFromLeft(kEnvelope), "Envelope 1");
	boxes.removeFromLeft(kEdge);
	Theme::drawSilkscreenModuleBox(g, boxes, "Sound");
}

void SoundPage::resized() {
	auto boxes = getLocalBounds().withTrimmedTop(kHeader).reduced(kEdge, 0).withTrimmedBottom(kEdge);
	auto const inside = [](juce::Rectangle<int> box) { return box.withTrimmedTop(22).reduced(8, 6); };
	auto const row = [this](juce::Rectangle<int> place, int first, int count) {
		int const width = place.getWidth() / count;
		for (int i = 0; i < count; i++) {
			knob(Part(first + i)).setBounds(place.removeFromLeft(width));
		}
	};
	auto filter = inside(boxes.removeFromLeft(kFilter));
	auto low = filter.removeFromBottom(96);
	mode_.setBounds(low.removeFromLeft(96).withSizeKeepingCentre(92, 24));
	row(low, kFrequency, 2);
	curve_.setBounds(filter);
	boxes.removeFromLeft(kEdge);
	auto envelope = inside(boxes.removeFromLeft(kEnvelope));
	row(envelope.removeFromBottom(96), kAttack, 4);
	envelope_.setBounds(envelope);
	boxes.removeFromLeft(kEdge);
	row(inside(boxes).removeFromBottom(96), kVolume, 1);
}

} // namespace deluge::vst
