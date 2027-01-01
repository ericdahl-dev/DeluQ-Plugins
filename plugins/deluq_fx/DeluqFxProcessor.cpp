#include "DeluqFxProcessor.h"
#include "common/denormal_guard.h"
#include <algorithm>
#include <cmath>
#include <limits>

namespace deluq::fx {
using deluge::vst::BlockResampler;
static_assert(BlockResampler::kInternalBlockSize <= int(Sound::kMostFrames));

DeluqFxProcessor::DeluqFxProcessor()
    : AudioProcessor(BusesProperties()
                         .withInput("Input", juce::AudioChannelSet::stereo(), true)
                         .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      parameters_(*this) {
	resampler_.prepare(BlockResampler::Mode::FxStereoInOut, 44100.0, 512);
	setLatencySamples(resampler_.getLatencySamples());
}

void DeluqFxProcessor::prepareToPlay(double sampleRate, int samplesPerBlock) {
	resampler_.prepare(BlockResampler::Mode::FxStereoInOut, sampleRate, std::max(1, samplesPerBlock));
	setLatencySamples(resampler_.getLatencySamples());
	sound_->clear();
}

void DeluqFxProcessor::reset() {
	resampler_.reset();
	sound_->clear();
}

bool DeluqFxProcessor::isBusesLayoutSupported(BusesLayout const& layouts) const {
	return layouts.getMainInputChannelSet() == juce::AudioChannelSet::stereo()
	       && layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

void DeluqFxProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) {
	deluge::vst::ScopedNoDenormalsGuard const noDenormals;
	int const frames = buffer.getNumSamples();
	if (frames <= 0 || buffer.getNumChannels() < 2) {
		return;
	}
	if (auto* const head = getPlayHead()) {
		if (auto const position = head->getPosition()) {
			if (auto const bpm = position->getBpm(); bpm && std::isfinite(*bpm) && *bpm > 0) {
				tempo_ = std::clamp(*bpm, 1.0, 2000.0);
			}
		}
	}
	buffer.applyGain(1 / Sound::kHeadroom);
	float* const left = buffer.getWritePointer(0);
	float* const right = buffer.getWritePointer(1);
	resampler_.process(
	    left, right, left, right, frames, {},
	    [](void* self, std::span<StereoSample const> in, std::span<StereoSample> out, std::span<BlockResampler::TimedMidiEvent const>) {
		    auto& its = *static_cast<DeluqFxProcessor*>(self);
		    Settings settings = its.parameters_.settings();
		    settings.sixteenth = BlockResampler::kInternalSampleRate * 15 / its.tempo_;
		    its.sound_->render(settings, in, out);
	    },
	    this);
	buffer.applyGain(Sound::kHeadroom);
}

void DeluqFxProcessor::processBlockBypassed(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) {
	buffer.clear();
	processBlock(buffer, midi); // so that what sounded has died away when it is turned on again
	buffer.clear();
}

double DeluqFxProcessor::getTailLengthSeconds() const {
	auto const settings = parameters_.settings();
	// HAZE's feedback can go round for ever: with dense grains it does at 35 % already. A reverb's largest rooms ring for a minute or more
	bool const goesOn = settings.effect == Effect::haze ? settings.freeze || settings.haze.get(hosted::haze::Control::feedback) > 0
	                                                    : settings.reverb.room > 0.7f;
	return goesOn ? std::numeric_limits<double>::infinity() : 12.0;
}

juce::AudioProcessorEditor* DeluqFxProcessor::createEditor() {
	return new juce::GenericAudioProcessorEditor(*this);
}

void DeluqFxProcessor::getStateInformation(juce::MemoryBlock& state) {
	auto const text = toText(parameters_.settings());
	state.replaceAll(text.toRawUTF8(), text.getNumBytesAsUTF8());
}

void DeluqFxProcessor::setStateInformation(void const* data, int size) {
	if (data == nullptr || size <= 0) {
		return;
	}
	if (auto const settings = fromText(juce::String::fromUTF8(static_cast<char const*>(data), size))) {
		parameters_.put(*settings);
	}
}

} // namespace deluq::fx

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() {
	return new deluq::fx::DeluqFxProcessor();
}
