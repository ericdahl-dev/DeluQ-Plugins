// A small page for a plain sound of the Deluge's own: eight settings, over DeluqEngine.h alone. For the trial in tests/board_synth; the
// big screens beside it are still tied to the older engine.
#pragma once
#include "plugins/deluq/DeluqEngine.h"
#include "plugins/deluq/deluge_screens/ui/deluge_knob.h"
#include "plugins/deluq/deluge_screens/ui/deluge_look_and_feel.h"
#include "plugins/deluq/deluge_screens/ui/envelope_graph.h"
#include "plugins/deluq/deluge_screens/ui/filter_curve_display.h"
#include <array>
#include <functional>

namespace deluge::vst {

class SoundPage final : public juce::Component, private juce::Timer {
public:
	static constexpr int kWidth = 640, kHeight = 300;
	enum Part { kMode, kFrequency, kResonance, kAttack, kDecay, kSustain, kRelease, kVolume, kParts };

	explicit SoundPage(deluq::Engine& engine);
	~SoundPage() override;

	/// Shows another sound's settings if one was loaded since; the page does so by itself, ten times a second.
	void look();

	void paint(juce::Graphics& g) override;
	void resized() override;

	// For the test, which moves them as a hand does
	ui::DelugeKnob& knob(Part part) { return *knobs_[size_t(part - kFrequency)]; }
	juce::ComboBox& mode() { return mode_; }
	ui::EnvelopeGraph& envelope() { return envelope_; }
	ui::FilterCurveDisplay& curve() { return curve_; }

private:
	void timerCallback() override { look(); }
	/// What the engine has, on every control
	void show();
	void turn(Part part, int32_t value);
	[[nodiscard]] float place(Part part) const;

	deluq::Engine& engine_;
	std::array<int, kParts> setting_{}; ///< each part's place in the engine's table
	uint32_t shown_ = 0;
	DelugeLookAndFeel look_;
	std::array<std::unique_ptr<ui::DelugeKnob>, kParts - kFrequency> knobs_;
	juce::ComboBox mode_;
	ui::FilterCurveDisplay curve_;
	ui::EnvelopeGraph envelope_;
	ui::EnvelopeGraph::Params held_; ///< what envelope_ had before a hand moved it
};

} // namespace deluge::vst
