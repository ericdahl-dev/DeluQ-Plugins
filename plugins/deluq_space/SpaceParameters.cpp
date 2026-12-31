#include "SpaceParameters.h"
#include <algorithm>
#include <cmath>
#include <functional>
#include <memory>

namespace deluq::space {
namespace {
namespace haze = hosted::haze;
using haze::Control;
using haze::Mode;
using juce::String;

constexpr int kVersion = 1;

// ---- what a value says ----

String percent(int value) {
	return String(value) + " %";
}
String semitones(int value) {
	return (value > 0 ? "+" : "") + String(value) + " st";
}
String decibels(int value) {
	int const db = haze::returnDecibels(value);
	return value == 0 ? String("OFF") : (db > 0 ? "+" : "") + String(db) + " dB";
}
String tone(int value) {
	return value == 50  ? String("OPEN")
	       : value < 50 ? "Below " + String(juce::roundToInt(haze::toneLowpass(value))) + " Hz"
	                    : "Above " + String(juce::roundToInt(haze::toneHighpass(value))) + " Hz";
}

/// The reverb's filters, as deluge::dsp::reverb::Base::calcFilterCutoff() has them: Hz at 0, and what the curve is multiplied by.
struct Cutoff {
	float least, scale;
	[[nodiscard]] float hertz(float value) const { return least + (std::exp(1.5f * value) - 1) * scale; }
	[[nodiscard]] float value(float hertz) const { return std::log(std::max(hertz - least, 0.0f) / scale + 1) / 1.5f; }
};
constexpr Cutoff kHighpass{20.0f, 150.0f}, kLowpass{0.0f, 5083.74f};

// ---- the parameters ----

template <typename Parameter>
Parameter* add(juce::AudioProcessor& processor, std::unique_ptr<Parameter> parameter) {
	Parameter* const its = parameter.get();
	processor.addParameter(parameter.release());
	return its;
}
juce::ParameterID id(int number) {
	return {String(number), 1};
}

juce::AudioParameterInt* number(juce::AudioProcessor& processor, int number, char const* name, haze::Range range, int start,
                                String (*says)(int)) {
	auto const text = [says](int value, int) { return says(value); };
	auto const value = [says, range](String const& typed) {
		for (int i = range.least; i <= range.most; i++) {
			if (says(i).equalsIgnoreCase(typed.trim())) {
				return i;
			}
		}
		int const least = says == decibels ? 49 : 0; // typed without a unit
		return std::clamp(typed.getIntValue() + least, int(range.least), int(range.most));
	};
	return add(processor, std::make_unique<juce::AudioParameterInt>(
	                          id(number), name, range.least, range.most, start,
	                          juce::AudioParameterIntAttributes().withStringFromValueFunction(text).withValueFromStringFunction(value)));
}

/// One of the reverb's, 0 to 1. Its menu on DeluQ counts them from 0 to 50.
juce::AudioParameterFloat* part(juce::AudioProcessor& processor, int number, char const* name, float start, Cutoff const* cutoff) {
	auto const text = [cutoff](float value, int) {
		return cutoff != nullptr ? String(juce::roundToInt(cutoff->hertz(value))) + " Hz"
		                         : String(juce::roundToInt(value * 50)) + " of 50";
	};
	auto const value = [cutoff](String const& typed) {
		float const said = typed.getFloatValue();
		return std::clamp(cutoff != nullptr ? cutoff->value(said) : said / 50, 0.0f, 1.0f);
	};
	return add(processor, std::make_unique<juce::AudioParameterFloat>(
	                          id(number), name, juce::NormalisableRange<float>(0, 1), start,
	                          juce::AudioParameterFloatAttributes().withStringFromValueFunction(text).withValueFromStringFunction(value)));
}

struct Row {
	char const* name;
	String (*says)(int); ///< none: one of haze::kTimes
};
constexpr Row kRows[haze::kModes][haze::kControls] = {
    {{"Grain Position", percent},
     {"Grain Size", percent},
     {"Grain Pitch", semitones},
     {"Grain Density", percent},
     {"Grain Smooth", percent},
     {"Grain Feedback", percent},
     {"Grain Reverb", percent},
     {"Grain Return", decibels}},
    {{"Echo Time", nullptr},
     {"Echo Loop", nullptr},
     {"Echo Pitch", semitones},
     {"Echo Blur", percent},
     {"Echo Tone", tone},
     {"Echo Feedback", percent},
     {"Echo Reverb", percent},
     {"Echo Return", decibels}},
};

// ---- a song's text ----

constexpr char const* kReverbNames[] = {"roomSize", "dampening", "width", "hpf", "lpf"};
constexpr float ReverbSettings::* kReverbValues[] = {&ReverbSettings::room, &ReverbSettings::damping, &ReverbSettings::width,
                                                     &ReverbSettings::highpass, &ReverbSettings::lowpass};
constexpr char const* kHazeNames[haze::kControls] = {"position", "size", "pitch", "density", "smooth", "feedback", "reverb", "return"};

String nameOf(int mode, int control) {
	return kHazeNames[control] + String(mode);
}
} // namespace

Parameters::Parameters(juce::AudioProcessor& processor) {
	Settings const start;
	effect_ = add(processor, std::make_unique<juce::AudioParameterChoice>(id(1), "Effect", juce::StringArray{"REVERB", "HAZE"}, 0));

	model_ = add(processor, std::make_unique<juce::AudioParameterChoice>(
	                            id(101), "Reverb Model", juce::StringArray{"1 CLASSIC", "2 PLATE", "3 DIGITAL"}, start.reverb.model));
	reverb_ = {part(processor, 102, "Reverb Room", start.reverb.room, nullptr),
	           part(processor, 103, "Reverb Damping", start.reverb.damping, nullptr),
	           part(processor, 104, "Reverb Width", start.reverb.width, nullptr),
	           part(processor, 105, "Reverb High-pass", start.reverb.highpass, &kHighpass),
	           part(processor, 106, "Reverb Low-pass", start.reverb.lowpass, &kLowpass)};

	mode_ = add(processor, std::make_unique<juce::AudioParameterChoice>(id(201), "HAZE Mode", juce::StringArray{"GRANULAR", "DELAY"}, 0));
	freeze_ = add(processor, std::make_unique<juce::AudioParameterBool>(
	                             id(202), "HAZE Freeze", false,
	                             juce::AudioParameterBoolAttributes().withStringFromValueFunction(
	                                 [](bool on, int) { return String(on ? "FROZEN" : "OFF"); })
	                                 .withValueFromStringFunction([](String const& typed) {
		                                 return typed.trim().equalsIgnoreCase("FROZEN") || typed.getIntValue() != 0;
	                                 })));
	juce::StringArray times;
	for (auto const& time : haze::kTimes) {
		times.add(time.name);
	}
	for (int mode = 0; mode < haze::kModes; mode++) {
		for (int control = 0; control < haze::kControls; control++) {
			auto const& row = kRows[mode][control];
			int const its = 211 + 10 * mode + control; // 211 to 218, 221 to 228
			int const value = start.haze.get(Mode(mode), Control(control));
			if (row.says == nullptr) {
				haze_[size_t(mode)][size_t(control)] =
				    add(processor, std::make_unique<juce::AudioParameterChoice>(id(its), row.name, times, value));
			}
			else {
				haze_[size_t(mode)][size_t(control)] =
				    number(processor, its, row.name, haze::rangeOf(Mode(mode), Control(control)), value, row.says);
			}
		}
	}
	spread_ = number(processor, 219, "Grain Spread", {0, 100}, start.haze.spread, percent);
}

Settings Parameters::settings() const {
	Settings now;
	now.effect = Effect(effect_->getIndex());
	now.reverb.model = model_->getIndex();
	for (size_t i = 0; i < reverb_.size(); i++) {
		now.reverb.*kReverbValues[i] = reverb_[i]->get();
	}
	now.haze.mode = Mode(mode_->getIndex());
	now.haze.spread = int8_t(spread_->get());
	for (int mode = 0; mode < haze::kModes; mode++) {
		for (int control = 0; control < haze::kControls; control++) {
			auto const& parameter = *haze_[size_t(mode)][size_t(control)];
			now.haze.set(Mode(mode), Control(control), juce::roundToInt(parameter.convertFrom0to1(parameter.getValue())));
		}
	}
	now.freeze = freeze_->get();
	return now;
}

void Parameters::put(Settings const& settings) {
	auto const set = [](juce::RangedAudioParameter& parameter, float value) {
		parameter.setValueNotifyingHost(parameter.convertTo0to1(value));
	};
	for (size_t i = 0; i < reverb_.size(); i++) {
		set(*reverb_[i], settings.reverb.*kReverbValues[i]);
	}
	for (int mode = 0; mode < haze::kModes; mode++) {
		for (int control = 0; control < haze::kControls; control++) {
			set(*haze_[size_t(mode)][size_t(control)], settings.haze.get(Mode(mode), Control(control)));
		}
	}
	set(*spread_, settings.haze.spread);
	set(*freeze_, settings.freeze ? 1.0f : 0.0f);
	set(*model_, float(settings.reverb.model));
	set(*mode_, float(settings.haze.mode));
	set(*effect_, float(settings.effect));
}

String toText(Settings const& settings) {
	juce::XmlElement root("deluqSpace");
	root.setAttribute("version", kVersion);
	root.setAttribute("effect", int(settings.effect));
	auto& reverb = *root.createNewChildElement("reverb");
	for (size_t i = 0; i < std::size(kReverbNames); i++) {
		reverb.setAttribute(kReverbNames[i], int(std::min(std::llround(double(settings.reverb.*kReverbValues[i]) * 2147483648.0), 2147483647ll)));
	}
	reverb.setAttribute("model", settings.reverb.model);
	auto& texture = *root.createNewChildElement("deluqHaze");
	texture.setAttribute("mode", int(settings.haze.mode));
	texture.setAttribute("spread", settings.haze.spread);
	for (int mode = 0; mode < haze::kModes; mode++) {
		for (int control = 0; control < haze::kControls; control++) {
			texture.setAttribute(nameOf(mode, control), settings.haze.get(Mode(mode), Control(control)));
		}
	}
	return root.toString();
}

std::optional<Settings> fromText(String const& text) {
	juce::XmlDocument document(text);
	auto const root = document.getDocumentElement(); // of a text that was cut off it gives what there is
	if (root == nullptr || document.getLastParseError().isNotEmpty() || !root->hasTagName("deluqSpace") || !root->hasAttribute("version")) {
		return std::nullopt;
	}
	Settings settings;
	settings.effect = root->getIntAttribute("effect") == int(Effect::haze) ? Effect::haze : Effect::reverb;
	if (auto const* const reverb = root->getChildByName("reverb")) {
		int const model = reverb->getIntAttribute("model", 0); // a song from before there was a choice has the first
		settings.reverb.model = model >= 0 && model <= 2 ? model : 0;
		for (size_t i = 0; i < std::size(kReverbNames); i++) {
			if (reverb->hasAttribute(kReverbNames[i])) {
				int const value = reverb->getIntAttribute(kReverbNames[i]);
				bool const isOldWidth = i == 2 && value == INT32_MIN; // written so by an old firmware, for the most
				settings.reverb.*kReverbValues[i] = isOldWidth ? 1.0f : std::max(float(value) / 2147483648.0f, 0.0f);
			}
		}
	}
	if (auto const* const texture = root->getChildByName("deluqHaze")) {
		int const mode = texture->getIntAttribute("mode");
		settings.haze.mode = mode >= 0 && mode < haze::kModes ? Mode(mode) : Mode::granular;
		settings.haze.spread = int8_t(std::clamp(texture->getIntAttribute("spread", settings.haze.spread), 0, 100));
		for (int of = 0; of < haze::kModes; of++) {
			for (int control = 0; control < haze::kControls; control++) {
				settings.haze.set(Mode(of), Control(control),
				                  texture->getIntAttribute(nameOf(of, control), settings.haze.get(Mode(of), Control(control))));
			}
		}
	}
	return settings;
}

} // namespace deluq::space
