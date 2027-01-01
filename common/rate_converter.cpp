#include "common/rate_converter.h"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#endif
#include <CDSPResampler.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <numeric>

namespace deluge::vst {

namespace {
constexpr double kEngineRate = 44100.0;
constexpr int kTapsAtEngineRate = 72;
constexpr double kKaiserBeta = 10.06; // 100 dB
constexpr int kMaxPhases = 1280;      // enough for 384 kHz
constexpr int kLanes = 8;

// The modified Bessel function of the first kind, order 0 (std::cyl_bessel_i is missing in libc++)
double besselI0(double x) {
	double sum = 1.0;
	double term = 1.0;
	for (int k = 1; term > sum * 1e-17; ++k) {
		term *= (x / (2.0 * k)) * (x / (2.0 * k));
		sum += term;
	}
	return sum;
}

// Adds up in lanes, which the compiler may vectorize without reordering floating point sums itself
float dot(const float* a, const float* b, int numTaps) {
	std::array<float, kLanes> sums{};
	for (int i = 0; i < numTaps; i += kLanes) {
		for (int lane = 0; lane < kLanes; ++lane) {
			sums[lane] += a[i + lane] * b[i + lane];
		}
	}
	return std::accumulate(sums.begin(), sums.end(), 0.0f);
}
} // namespace

RateConverter::RateConverter() = default;
RateConverter::~RateConverter() = default;

void RateConverter::prepare(double fromRate, double toRate, int maxInputSamples) {
	maxInput_ = std::max(1, maxInputSamples);
	coefficients_.clear();
	r8brainL_.reset();
	r8brainR_.reset();

	const auto isWhole = [](double rate) { return std::abs(rate - std::round(rate)) < 1e-6; };
	if (isWhole(fromRate) && isWhole(toRate) && std::min(fromRate, toRate) >= kEngineRate) {
		const auto from = static_cast<int>(std::lround(fromRate));
		const auto to = static_cast<int>(std::lround(toRate));
		const int common = std::gcd(from, to);
		if (std::max(from, to) / common <= kMaxPhases) {
			prepareSinc(to / common, from / common, fromRate);
		}
	}
	if (!isShortSinc()) {
		// ReqTransBand = 2.0% preserves >20 kHz passband flat with >180 dB stopband attenuation (CDSPResampler24).
		r8brainL_ = std::make_unique<r8b::CDSPResampler24>(fromRate, toRate, maxInput_, 2.0);
		r8brainR_ = std::make_unique<r8b::CDSPResampler24>(fromRate, toRate, maxInput_, 2.0);
		r8brainInL_.assign(static_cast<std::size_t>(maxInput_), 0.0);
		r8brainInR_.assign(static_cast<std::size_t>(maxInput_), 0.0);
		delay_ = r8brainL_->getInLenBeforeOutStart();
	}

	const auto maxOutput = isShortSinc() ? static_cast<std::size_t>(std::ceil(maxInput_ * (toRate / fromRate))) + 2
	                                     : static_cast<std::size_t>(r8brainL_->getMaxOutLen(maxInput_));
	outL_.assign(maxOutput, 0.0f);
	outR_.assign(maxOutput, 0.0f);
	clear();
}

void RateConverter::prepareSinc(int phases, int step, double inputRate) {
	// Cut off at 22.05 kHz over the same stretch of time at any rate
	const double cutoff = kEngineRate / inputRate; // of the input's Nyquist frequency
	taps_ = (static_cast<int>(std::ceil(kTapsAtEngineRate / cutoff)) + kLanes - 1) / kLanes * kLanes;
	phases_ = phases;
	step_ = step;
	const int half = taps_ / 2;
	delay_ = half;

	coefficients_.resize(static_cast<std::size_t>(phases_) * static_cast<std::size_t>(taps_));
	std::vector<double> row(static_cast<std::size_t>(taps_));
	for (int phase = 0; phase < phases_; ++phase) {
		for (int tap = 0; tap < taps_; ++tap) {
			const double distance = (tap - (half - 1)) - static_cast<double>(phase) / phases_;
			const double x = std::numbers::pi * cutoff * distance;
			const double edge = distance / half;
			const double window = besselI0(kKaiserBeta * std::sqrt(std::max(0.0, 1.0 - edge * edge)));
			row[static_cast<std::size_t>(tap)] = (x == 0.0 ? 1.0 : std::sin(x) / x) * window;
		}
		const double sum = std::accumulate(row.begin(), row.end(), 0.0);
		std::transform(row.begin(), row.end(), coefficients_.begin() + static_cast<std::ptrdiff_t>(phase) * taps_,
		               [sum](double value) { return static_cast<float>(value / sum); });
	}
	historyL_.assign(static_cast<std::size_t>(taps_ + maxInput_ + step_ / phases_ + 1), 0.0f);
	historyR_.assign(historyL_.size(), 0.0f);
}

void RateConverter::clear() noexcept {
	if (isShortSinc()) {
		std::fill(historyL_.begin(), historyL_.end(), 0.0f);
		std::fill(historyR_.begin(), historyR_.end(), 0.0f);
		held_ = taps_ / 2 - 1; // silence before the first input sample
		position_ = 0;
		phase_ = 0;
	}
	if (r8brainL_ && r8brainR_) {
		r8brainL_->clear();
		r8brainR_->clear();
	}
}

int RateConverter::process(const float* left, const float* right, int numSamples) {
	numSamples = std::min(numSamples, maxInput_);
	if (!isShortSinc()) {
		std::copy_n(left, numSamples, r8brainInL_.begin());
		std::copy_n(right, numSamples, r8brainInR_.begin());
		double* outL = nullptr;
		double* outR = nullptr;
		const int numL = r8brainL_->process(r8brainInL_.data(), numSamples, outL);
		const int numR = r8brainR_->process(r8brainInR_.data(), numSamples, outR);
		const int numOut = std::min(numL, numR);
		std::transform(outL, outL + numOut, outL_.begin(), [](double value) { return static_cast<float>(value); });
		std::transform(outR, outR + numOut, outR_.begin(), [](double value) { return static_cast<float>(value); });
		return numOut;
	}

	std::copy_n(left, numSamples, historyL_.begin() + held_);
	std::copy_n(right, numSamples, historyR_.begin() + held_);
	held_ += numSamples;

	int numOut = 0;
	while (position_ + taps_ <= held_) {
		const float* const row = coefficients_.data() + static_cast<std::ptrdiff_t>(phase_) * taps_;
		outL_[static_cast<std::size_t>(numOut)] = dot(historyL_.data() + position_, row, taps_);
		outR_[static_cast<std::size_t>(numOut)] = dot(historyR_.data() + position_, row, taps_);
		++numOut;
		phase_ += step_;
		position_ += phase_ / phases_;
		phase_ %= phases_;
	}

	// The next output may begin past what is held, when going down by more than one sample at a time
	const int used = std::min(position_, held_);
	std::copy(historyL_.begin() + used, historyL_.begin() + held_, historyL_.begin());
	std::copy(historyR_.begin() + used, historyR_.begin() + held_, historyR_.begin());
	held_ -= used;
	position_ -= used;
	return numOut;
}

} // namespace deluge::vst
