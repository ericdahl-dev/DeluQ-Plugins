// The latency trial's onset finder against signals whose onset is known (onset.h). No plugin, no JUCE.
#include "onset.h"
#include <cmath>
#include <cstdio>
#include <vector>

namespace {
int failures = 0;
void expect(bool ok, char const* what) {
	if (!ok) {
		std::fprintf(stderr, "FAILED: %s\n", what);
		failures++;
	}
}
// A sharp note: silence, then a decaying tone from `start` on, at `rate`, with a little noise before it.
std::vector<float> note(int64_t length, int64_t start, double rate, double noise) {
	std::vector<float> x((size_t)length);
	uint32_t seed = 12345;
	for (int64_t i = 0; i < length; i++) {
		seed = seed * 1664525u + 1013904223u;
		double const n = ((double)(seed >> 8) / 8388608.0 - 1.0) * noise;
		double tone = 0;
		if (i >= start) {
			double const t = (double)(i - start) / rate;
			tone = std::cos(2 * M_PI * 440 * t) * std::exp(-t * 20);
		}
		x[(size_t)i] = (float)(tone + n);
	}
	return x;
}
} // namespace

int main() {
	expect(deluq_latency::findOnset(std::vector<float>(1000, 0.0f)) == -1, "silence has no onset");
	{
		std::vector<float> x(5000, 0.0f);
		x[1234] = 0.8f;
		expect(deluq_latency::findOnset(x) == 1234, "an impulse is found at its sample");
	}
	// The same note at every rate the trial uses: found at the sample it starts, with noise 60 dB down before it
	for (double rate : {44100.0, 48000.0, 96000.0, 192000.0}) {
		auto const x = note((int64_t)(rate * 0.5), (int64_t)(rate * 0.1), rate, 0.001);
		expect(deluq_latency::findOnset(x) == (int64_t)(rate * 0.1), "a note is found at the sample it starts");
	}
	// A signal with a known delay: the onset moves by the delay and by no more
	{
		auto const a = note(20000, 3000, 44100.0, 0.001);
		for (int64_t delay : {1, 64, 1764}) {
			std::vector<float> b((size_t)delay, 0.0f);
			b.insert(b.end(), a.begin(), a.end());
			expect(deluq_latency::findOnset(b) - deluq_latency::findOnset(a) == delay, "a delayed copy's onset moves by the delay");
		}
	}
	// Two channels: the earlier one counts
	{
		std::vector<float> l(4000, 0.0f), r(4000, 0.0f);
		l[2000] = 1.0f;
		r[1500] = 1.0f;
		expect(deluq_latency::findOnset(l, r) == 1500, "the earlier channel counts");
	}
	// A quiet start that rises: the onset is where it reaches a tenth of the peak, not where it first stirs
	{
		std::vector<float> x(4000, 0.0f);
		for (int i = 1000; i < 1100; i++) {
			x[(size_t)i] = (float)(i - 999) / 100.0f;
		}
		int64_t const at = deluq_latency::findOnset(x);
		expect(at >= 1009 && at <= 1010, "a ramp's onset is at a tenth of its peak");
	}
	return failures == 0 ? 0 : 1;
}
