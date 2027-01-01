// The latency trial's onset finder: where a sound starts in a rendered block, in samples. No JUCE, so that it can be tested alone.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <span>

namespace deluq_latency {
// The onset is the first sample whose size reaches `fraction` of the largest sample in the render. A tenth (-20 dB) is above
// the noise and the ringing of a resampler before an attack, and close enough to the attack's start for a sound with a sharp one.
// -1 if the render is silent (the largest sample is below `floor`).
inline int64_t findOnset(std::span<float const> left, std::span<float const> right = {}, double fraction = 0.1, double floor = 1e-4) {
	double peak = 0;
	for (auto x : left) {
		peak = std::max(peak, (double)std::fabs(x));
	}
	for (auto x : right) {
		peak = std::max(peak, (double)std::fabs(x));
	}
	if (peak < floor) {
		return -1;
	}
	double const level = peak * fraction;
	for (size_t i = 0; i < std::max(left.size(), right.size()); i++) {
		if ((i < left.size() && std::fabs(left[i]) >= level) || (i < right.size() && std::fabs(right[i]) >= level)) {
			return (int64_t)i;
		}
	}
	return -1;
}
} // namespace deluq_latency
