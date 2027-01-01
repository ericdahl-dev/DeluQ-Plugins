#include "common/block_resampler.h"
#include "common/rate_converter.h"
#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <cmath>
#include <numbers>
#include <span>
#include <vector>

using namespace deluge;
using namespace deluge::vst;

namespace {
constexpr double kEngineRate = 44100.0;

std::vector<float> sine(double frequency, double rate, int length, float level = 0.5f) {
	std::vector<float> out(static_cast<std::size_t>(length));
	for (int i = 0; i < length; ++i) {
		out[static_cast<std::size_t>(i)] =
		    level * static_cast<float>(std::sin(2.0 * std::numbers::pi * std::fmod(frequency * i / rate, 1.0)));
	}
	return out;
}

double decibels(double ratio) { return 20.0 * std::log10(std::max(ratio, 1e-12)); }

struct Fit {
	double level;  // of the sine at the frequency
	double phase;  // in samples, against a sine that starts at the first sample
	double others; // peak of everything else
};

/// Fits a sine by least squares to the samples from `from` on
Fit fit(const std::vector<float>& audio, std::size_t from, double frequency, double rate) {
	double ss = 0, cc = 0, sc = 0, sx = 0, cx = 0;
	const double w = 2.0 * std::numbers::pi * frequency / rate;
	for (std::size_t i = from; i < audio.size(); ++i) {
		const double s = std::sin(w * static_cast<double>(i));
		const double c = std::cos(w * static_cast<double>(i));
		ss += s * s, cc += c * c, sc += s * c, sx += s * audio[i], cx += c * audio[i];
	}
	const double det = ss * cc - sc * sc;
	const double a = (sx * cc - cx * sc) / det;
	const double b = (cx * ss - sx * sc) / det;
	double others = 0.0;
	for (std::size_t i = from; i < audio.size(); ++i) {
		const double at = w * static_cast<double>(i);
		others = std::max(others, std::abs(audio[i] - a * std::sin(at) - b * std::cos(at)));
	}
	return {std::hypot(a, b), -std::atan2(b, a) / w, others};
}

std::vector<float> convert(double from, double to, const std::vector<float>& in) {
	RateConverter converter;
	converter.prepare(from, to, 256);
	REQUIRE(converter.isShortSinc());
	std::vector<float> out;
	for (std::size_t at = 0; at < in.size(); at += 256) {
		const int n = static_cast<int>(std::min<std::size_t>(256, in.size() - at));
		const int got = converter.process(in.data() + at, in.data() + at, n);
		CHECK(std::equal(converter.left(), converter.left() + got, converter.right()));
		out.insert(out.end(), converter.left(), converter.left() + got);
	}
	return out;
}

void copyThrough(void*, std::span<const StereoSample> in, std::span<StereoSample> out,
                 std::span<const BlockResampler::TimedMidiEvent>) {
	std::copy(in.begin(), in.end(), out.begin());
}

/// What the synth path makes of a 1 kHz sine that the engine plays from its first sample on
void playSine(void* position, std::span<const StereoSample>, std::span<StereoSample> out,
              std::span<const BlockResampler::TimedMidiEvent>) {
	auto& at = *static_cast<int64_t*>(position);
	for (auto& sample : out) {
		const double value = 0.25 * std::sin(2.0 * std::numbers::pi * std::fmod(1000.0 * static_cast<double>(at++) / kEngineRate, 1.0));
		sample.l = sample.r = static_cast<int32_t>(value * 2147483647.0);
	}
}
} // namespace

TEST_CASE("RateConverterTest: flat up to 20 kHz, and nothing mirrors to below it", "[resampler]") {
	const double rate = GENERATE(48000.0, 88200.0, 96000.0, 176400.0, 192000.0, 384000.0);
	CAPTURE(rate);
	for (const double frequency : {50.0, 1000.0, 10000.0, 18000.0, 20000.0}) {
		CAPTURE(frequency);
		const Fit up = fit(convert(kEngineRate, rate, sine(frequency, kEngineRate, 12000)), 2000, frequency, rate);
		CHECK(std::abs(decibels(up.level / 0.5)) < 0.001);
		CHECK(std::abs(up.phase) < 0.01);
		CHECK(decibels(up.others / 0.5) < -98.0);
		const int length = static_cast<int>(rate / 4);
		const Fit down = fit(convert(rate, kEngineRate, sine(frequency, rate, length)), 2000, frequency, kEngineRate);
		CHECK(std::abs(decibels(down.level / 0.5)) < 0.001);
		CHECK(std::abs(down.phase) < 0.01);
		CHECK(decibels(down.others / 0.5) < -98.0);
	}
	for (double frequency = 24100.0; frequency < rate / 2.0; frequency *= 1.17) {
		CAPTURE(frequency);
		const auto down = convert(rate, kEngineRate, sine(frequency, rate, static_cast<int>(rate / 4)));
		float peak = 0.0f;
		std::for_each(down.begin() + 2000, down.end(), [&](float x) { peak = std::max(peak, std::abs(x)); });
		CHECK(decibels(peak / 0.5) < -98.0);
	}
}

TEST_CASE("RateConverterTest: unusual rates still convert", "[resampler]") {
	RateConverter converter;
	for (const double rate : {22050.0, 32000.0, 47952.0, 48000.5}) {
		CAPTURE(rate);
		converter.prepare(kEngineRate, rate, 256);
		CHECK_FALSE(converter.isShortSinc());
	}
}

TEST_CASE("BlockResamplerTest: a short delay, as reported, whatever the block size", "[resampler][latency]") {
	const double rate = GENERATE(48000.0, 88200.0, 96000.0, 176400.0, 192000.0);
	const bool isSynth = GENERATE(false, true);
	CAPTURE(rate, isSynth);
	const auto in = sine(1000.0, rate, 30000, 0.25f);
	std::vector<float> first;
	for (const int blockSize : {512, 1, 7, 64, 333, 2048}) {
		CAPTURE(blockSize);
		BlockResampler resampler;
		resampler.prepare(isSynth ? BlockResampler::Mode::SynthOutputOnly : BlockResampler::Mode::FxStereoInOut, rate, blockSize);
		CHECK(resampler.getLatencySamples() / rate < (isSynth ? 0.0024 : 0.0033));
		std::vector<float> left(in.size());
		std::vector<float> right(in.size());
		int64_t position = 0;
		for (std::size_t at = 0; at < in.size(); at += static_cast<std::size_t>(blockSize)) {
			const int n = static_cast<int>(std::min(in.size() - at, static_cast<std::size_t>(blockSize)));
			resampler.process(in.data() + at, in.data() + at, left.data() + at, right.data() + at, n, {},
			                  isSynth ? playSine : copyThrough, &position);
		}
		if (first.empty()) {
			first = left;
			const Fit whole = fit(left, 4000, 1000.0, rate);
			CHECK(std::abs(decibels(whole.level / 0.25)) < 0.001);
			CHECK(decibels(whole.others / 0.25) < -98.0); // a gap or a repeated sample would be far louder
			CHECK(std::abs(std::remainder(whole.phase - resampler.getLatencySamples(), rate / 1000.0)) <= 0.51);
		}
		CHECK(left == first);
		CHECK(right == first);
	}
}
