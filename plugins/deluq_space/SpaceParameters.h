// DeluQ Space's settings as a host's parameters and as the text that a saved set holds.
//
// A host stores automation by a parameter's ID, so an ID THAT HAS BEEN RELEASED KEEPS ITS MEANING, ITS RANGE AND ITS PLACE. A new one goes
// at the end. HAZE's two modes have parameters of their own, as each keeps its own eight values in a song, so none changes its meaning.
#pragma once
#include "SpaceSound.h"
#include <array>
#include <juce_audio_processors/juce_audio_processors.h>
#include <optional>

namespace deluq::space {

class Parameters {
public:
	/// Adds them all to the processor, which owns them.
	explicit Parameters(juce::AudioProcessor& processor);

	/// From any thread. The sixteenth is the caller's to set.
	[[nodiscard]] Settings settings() const;
	void put(Settings const& settings);

private:
	juce::AudioParameterChoice* effect_;
	juce::AudioParameterChoice* model_;
	std::array<juce::AudioParameterFloat*, 5> reverb_{};
	juce::AudioParameterChoice* mode_;
	juce::AudioParameterBool* freeze_;
	std::array<std::array<juce::RangedAudioParameter*, hosted::haze::kControls>, hosted::haze::kModes> haze_{};
	juce::AudioParameterInt* spread_;
};

/// <deluqSpace version="1" effect="0"> with a song's own two elements in it, <reverb roomSize="..." ... /> and <deluqHaze mode="0" ... />, so
/// whoever makes a set can copy them from the song's file. FREEZE isn't saved, as on DeluQ: the second it held is gone.
juce::String toText(Settings const& settings);
/// The version is only written, for a person or a later version to see who wrote it: no version refuses another's text. So what a released
/// name means never changes. Something new gets a new name, and without it a text means what it always did.
/// What isn't there is as a song's file without it is read, and what is out of range is brought into it. Nothing if it is no such text.
std::optional<Settings> fromText(juce::String const& text);

} // namespace deluq::space
