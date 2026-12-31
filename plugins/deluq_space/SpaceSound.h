// DeluQ Space's sound, at 44.1 kHz: what is sent goes through the song's reverb or through HAZE, and only what they give back comes out.
#pragma once
#include "dsp/reverb/reverb.hpp"
#include "dsp/stereo_sample.h"
#include "haze/haze_texture.h"
#include <array>
#include <optional>
#include <span>

namespace deluq::space {

enum class Effect { reverb, haze };

/// The song's reverb, as a song holds it: each value 0 to 1.
struct ReverbSettings {
	int model = 1; ///< deluge::dsp::Reverb::Model
	float room = 0.6f, damping = 0.72f, width = 1, highpass = 0, lowpass = 1;
	bool operator==(ReverbSettings const&) const = default;
};

struct Settings {
	Effect effect = Effect::reverb;
	ReverbSettings reverb;
	hosted::haze::Settings haze;
	bool freeze = false;
	double sixteenth = 5512.5; ///< samples at 44.1 kHz
};

class Sound {
public:
	/// What render() takes and gives is this much under the host's level, so that a return on which many tracks add up isn't cut.
	static constexpr int kHeadroomBits = 3;
	static constexpr float kHeadroom = 1 << kHeadroomBits;
	static constexpr size_t kMostFrames = 64;

	/// Silence, as new. It fills some 0.5 MB but takes no memory.
	void clear() { isNew_ = true; }
	/// At most kMostFrames. It allocates nothing and waits for nothing.
	void render(Settings const& settings, std::span<StereoSample const> in, std::span<StereoSample> out);

private:
	void begin(Settings const& settings);
	void renderReverb(ReverbSettings const& settings, std::span<StereoSample const> in, std::span<StereoSample> out);
	void renderHaze(Settings const& settings, std::span<StereoSample const> in, std::span<StereoSample> out);

	bool isNew_ = true;
	Effect effect_ = Effect::reverb;
	int model_ = 0;
	float fade_ = 1; ///< To 0 and back round a change of the effect or of the reverb's model
	deluge::dsp::Reverb reverb_;
	std::optional<ReverbSettings> applied_;
	std::optional<hosted::haze::Texture> texture_{std::in_place};
	std::array<hazelib::FloatFrame, kMostFrames> frames_{};
};

} // namespace deluq::space
