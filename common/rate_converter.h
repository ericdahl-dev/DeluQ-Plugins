#pragma once

#include <cstddef>
#include <memory>
#include <vector>

namespace r8b {
class CDSPResampler24;
}

namespace deluge::vst {

/// Converts stereo audio between the engine's 44.1 kHz and the host's sample rate, without allocating in process().
///
/// To and from rates above 44.1 kHz that make a small exact ratio (48, 88.2, 96, 176.4, 192 kHz...) it is a windowed
/// sinc of 72 samples at 44.1 kHz: flat up to 20 kHz, and anything that would mirror to below 20 kHz is 100 dB down.
/// Only what lies above 20 kHz can leave a weaker mirror image, and that lies above 20 kHz too. This allows a wide
/// transition band, so it delays by 0.8 ms. Other rates use r8brain, which delays by up to 40 ms.
class RateConverter {
public:
	RateConverter();
	~RateConverter();
	RateConverter(const RateConverter&) = delete;
	RateConverter& operator=(const RateConverter&) = delete;

	void prepare(double fromRate, double toRate, int maxInputSamples);
	void clear() noexcept;

	/// Takes up to maxInputSamples() and returns how many samples left() and right() hold now
	int process(const float* left, const float* right, int numSamples);
	[[nodiscard]] const float* left() const noexcept { return outL_.data(); }
	[[nodiscard]] const float* right() const noexcept { return outR_.data(); }

	[[nodiscard]] int maxInputSamples() const noexcept { return maxInput_; }
	/// How many input samples it takes until the first output sample, which belongs to the first input sample
	[[nodiscard]] int delayInInputSamples() const noexcept { return delay_; }
	[[nodiscard]] bool isShortSinc() const noexcept { return !coefficients_.empty(); }

private:
	void prepareSinc(int phases, int step, double inputRate);

	int maxInput_{0};
	int delay_{0};
	std::vector<float> outL_;
	std::vector<float> outR_;

	// Sinc: one row of taps_ coefficients for each of phases_ positions between two input samples
	std::vector<float> coefficients_;
	int taps_{0};
	int phases_{1};
	int step_{1}; // from one output sample to the next, in phases
	int phase_{0};
	int position_{0}; // of the next output sample's first tap in the history
	int held_{0};
	std::vector<float> historyL_;
	std::vector<float> historyR_;

	std::unique_ptr<r8b::CDSPResampler24> r8brainL_;
	std::unique_ptr<r8b::CDSPResampler24> r8brainR_;
	std::vector<double> r8brainInL_;
	std::vector<double> r8brainInR_;
};

} // namespace deluge::vst
