#include "SpaceSound.h"
#include <algorithm>
#include <cstdint>

namespace deluq::space {
namespace {
constexpr float kFadeStep = 1.0f / 256; // 6 ms
constexpr float kFullScale = 2147483648.0f;

int32_t whole(int64_t sample) {
	return int32_t(std::clamp<int64_t>(sample, INT32_MIN, INT32_MAX));
}
} // namespace

void Sound::begin(Settings const& settings) {
	effect_ = settings.effect;
	if (effect_ == Effect::reverb) {
		model_ = settings.reverb.model;
		reverb_.setModel(static_cast<deluge::dsp::Reverb::Model>(model_)); // a new one, silent
		applied_.reset();
	}
	else {
		texture_.emplace();
	}
}

void Sound::render(Settings const& settings, std::span<StereoSample const> in, std::span<StereoSample> out) {
	if (isNew_) {
		isNew_ = false;
		fade_ = 1;
		begin(settings);
	}
	auto const changes = [&] {
		return settings.effect != effect_ || (effect_ == Effect::reverb && settings.reverb.model != model_);
	};
	if (changes() && fade_ <= 0) {
		begin(settings);
	}
	// What goes in is faded too: the next one would hear a tone begin with a step, and HAZE would play that again and again
	float const step = changes() ? -kFadeStep : kFadeStep;
	bool const fades = fade_ < 1 || step < 0;
	alignas(64) std::array<StereoSample, kMostFrames> faded;
	auto fade = [step, gain = fade_](std::span<StereoSample const> from, std::span<StereoSample> to) mutable {
		for (size_t i = 0; i < to.size(); i++) {
			gain = std::clamp(gain + step, 0.0f, 1.0f);
			to[i].l = int32_t(double(from[i].l) * gain);
			to[i].r = int32_t(double(from[i].r) * gain);
		}
		return gain;
	};
	auto fadeOut = fade; // from the same gain on
	if (fades) {
		fade(in, std::span(faded.data(), in.size()));
		in = std::span<StereoSample const>(faded.data(), in.size());
	}
	if (effect_ == Effect::reverb) {
		renderReverb(settings.reverb, in, out);
	}
	else {
		renderHaze(settings, in, out);
	}
	if (fades) {
		fade_ = fadeOut(out, out);
	}
}

void Sound::renderReverb(ReverbSettings const& settings, std::span<StereoSample const> in, std::span<StereoSample> out) {
	if (settings != applied_) {
		applied_ = settings;
		reverb_.setRoomSize(settings.room);
		reverb_.setDamping(settings.damping);
		reverb_.setWidth(settings.width);
		reverb_.setHPF(settings.highpass);
		reverb_.setLPF(settings.lowpass);
	}

	// A track's file, and what the DeluQ plugin gives, is the engine's level with four doublings. A send of 50 gives the reverb a
	// sixteenth of left and right added (as deluge_fx's reverbReturn, which was measured against the engine).
	alignas(64) std::array<int32_t, kMostFrames> sent;
	alignas(64) std::array<StereoSample, kMostFrames> wet{};
	for (size_t i = 0; i < in.size(); i++) {
		sent[i] = int32_t((int64_t(in[i].l) + in[i].r) >> (8 - kHeadroomBits));
	}
	reverb_.setPanLevels(1 << 29, 1 << 29);
	reverb_.process(std::span(sent.data(), in.size()), std::span(wet.data(), in.size()));
	for (size_t i = 0; i < out.size(); i++) {
		out[i].l = whole(int64_t(wet[i].l) * (1 << (4 - kHeadroomBits)));
		out[i].r = whole(int64_t(wet[i].r) * (1 << (4 - kHeadroomBits)));
	}
}

void Sound::renderHaze(Settings const& settings, std::span<StereoSample const> in, std::span<StereoSample> out) {
	// HAZE's full scale in the engine, 2^27, is a track file's too.
	constexpr float kIn = kHeadroom / kFullScale, kOut = kFullScale / kHeadroom;
	for (size_t i = 0; i < in.size(); i++) {
		frames_[i] = {float(in[i].l) * kIn, float(in[i].r) * kIn};
	}
	texture_->set(hosted::haze::soundOf(settings.haze, settings.sixteenth, 0));
	texture_->freeze(settings.freeze);
	texture_->render(frames_.data(), frames_.data(), in.size()); // it reads each frame before it writes it
	for (size_t i = 0; i < out.size(); i++) {
		out[i].l = whole(int64_t(frames_[i].l * kOut));
		out[i].r = whole(int64_t(frames_[i].r * kOut));
	}
}

} // namespace deluq::space
