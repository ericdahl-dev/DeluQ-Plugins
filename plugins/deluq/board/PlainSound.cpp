#include "PlainSound.h"
#include <algorithm>
#include <array>
#include <vector>

namespace deluq::board {
namespace {
using Words = std::string_view;

// What a plain subtractive sound's file holds, as Sound::writeToFile() writes it. A name that isn't here is refused: samples, wavetables,
// the DX7, modulators, MIDI knobs, oscillator sync, and what a later firmware brings.
constexpr Words kTags[] = {
    "sound",     "osc1",      "osc2",       "lfo1",      "lfo2",       "lfo3",        "lfo4",     "unison",     "defaultParams",
    "envelope1", "envelope2", "envelope3",  "envelope4", "equalizer",  "patchCables", "patchCable", "depthControlledBy", "arpeggiator",
    "modKnobs",  "modKnob",   "midiOutput", "delay",     "sidechain",  "audioCompressor", "stutter",
};
constexpr Words kValues[] = {
    // the sound
    "firmwareVersion", "earliestCompatibleFirmware", "polyphonic", "voicePriority", "sideChainSend", "mode", "transpose", "cents", "modFXType",
    "modFXVersion", "lpfMode", "hpfMode", "filterRoute", "distortionMode", "clippingAmount", "stereoWidth", "maxVoices",
    // oscillators, LFOs, unison
    "type", "retrigPhase", "syncLevel", "syncType", "warbleVersion", "num", "detune", "spread",
    // parameters
    "portamento", "compressorShape", "oscAVolume", "oscAPulseWidth", "oscAWavetablePosition", "oscBVolume", "oscBPulseWidth",
    "oscBWavetablePosition", "noiseVolume", "volume", "pan", "lpfFrequency", "lpfResonance", "hpfFrequency", "hpfResonance", "lfo1Rate",
    "lfo2Rate", "lfo3Rate", "lfo4Rate", "modulator1Amount", "modulator1Feedback", "modulator2Amount", "modulator2Feedback",
    "modulator1PulseWidth", "modulator2PulseWidth", "carrier1Feedback", "carrier2Feedback", "pitchAdjust", "oscAPitchAdjust",
    "oscBPitchAdjust", "mod1PitchAdjust", "mod2PitchAdjust", "modFXRate", "modFXDepth", "delayRate", "delayFeedback", "reverbAmount",
    "arpeggiatorRate", "stutterRate", "sampleRateReduction", "bitCrush", "modFXOffset", "modFXFeedback", "compressorThreshold", "saturation",
    "arpeggiatorGate", "noteProbability", "bassProbability", "swapProbability", "glideProbability", "reverseProbability", "chordProbability",
    "ratchetProbability", "ratchetAmount", "sequenceLength", "chordPolyphony", "rhythm", "spreadVelocity", "spreadGate", "spreadOctave",
    "lpfMorph", "hpfMorph", "waveFold", "attack", "decay", "sustain", "release", "bass", "treble", "bassFrequency", "trebleFrequency",
    // cables and the gold knobs
    "source", "destination", "polarity", "amount", "controlsParam", "patchAmountFromSource", "patchAmountFromSecondSource",
    // the arpeggiator
    "numOctaves", "arpMode", "chordType", "noteMode", "octaveMode", "mpeVelocity", "stepRepeat", "randomizerLock", "kitArp", "notePattern",
    "lastLockedNoteProb", "lockedNoteProbArray", "lastLockedBassProb", "lockedBassProbArray", "lastLockedSwapProb", "lockedSwapProbArray",
    "lastLockedGlideProb", "lockedGlideProbArray", "lastLockedReverseProb", "lockedReverseProbArray", "lastLockedChordProb",
    "lockedChordProbArray", "lastLockedRatchetProb", "lockedRatchetProbArray", "lastLockedVelocitySpread", "lockedVelocitySpreadArray",
    "lastLockedGateSpread", "lockedGateSpreadArray", "lastLockedOctaveSpread", "lockedOctaveSpreadArray",
    // the rest
    "channel", "noteForDrum", "pingPong", "analog", "thresh", "ratio", "compHPF", "compBlend", "quantized", "reverse",
};

template <size_t N>
bool isOneOf(Words const (&some)[N], Words name) {
	return std::ranges::find(some, name) != std::end(some);
}

// A value of a tag, whether it is an attribute or a tag with text
bool isHere(Words tag, Words name, Words value) {
	static constexpr Words kOscillators[] = {"saw", "square", "sine", "triangle"};
	static constexpr Words kMissingEffects[] = {"grainFX", "trio"};
	if (name == "type") {
		return tag.starts_with("lfo") || (tag.starts_with("osc") && isOneOf(kOscillators, value));
	}
	if (name == "mode") {
		return tag == "arpeggiator" || value == "subtractive";
	}
	if (name == "modFXType") {
		return !isOneOf(kMissingEffects, value);
	}
	if (name == "channel") {
		return value == "255"; // none: this build sends no notes on, and would save the sound without
	}
	return isOneOf(kValues, name);
}

Words trimmed(Words text) {
	size_t const from = text.find_first_not_of(" \t\r\n");
	return from == text.npos ? Words() : text.substr(from, text.find_last_not_of(" \t\r\n") + 1 - from);
}
} // namespace

Kind kindOf(std::string_view text, std::string_view& why) {
	constexpr Words kBlank = " \t\r\n", kEndOfName = " \t\r\n=/>";
	std::vector<Words> open; // the tags around this place
	bool hosted = false, done = false;
	why = {};
	auto const see = [&](Words tag, Words name, Words value) {
		hosted |= tag == "sound" && name == "hostedEngine";
		if (why.empty() && !isHere(tag, name, value)) {
			why = name;
		}
	};
	for (size_t at = 0;;) {
		size_t const tag = text.find('<', at);
		if (!trimmed(text.substr(at, tag == text.npos ? tag : tag - at)).empty()) {
			return Kind::Damaged; // text that no tag asks for
		}
		if (tag == text.npos) {
			break;
		}
		at = tag + 1;
		if (text.substr(at).starts_with("?")) {
			at = text.find("?>", at);
			if (at == text.npos) {
				return Kind::Damaged;
			}
			at += 2;
			continue;
		}
		if (text.substr(at).starts_with("/")) {
			size_t const end = text.find('>', at);
			if (end == text.npos || open.empty() || trimmed(text.substr(at + 1, end - at - 1)) != open.back()) {
				return Kind::Damaged;
			}
			open.pop_back();
			done |= open.empty();
			at = end + 1;
			continue;
		}
		size_t end = text.find_first_of(kEndOfName, at);
		if (end == text.npos || end == at || done) {
			return Kind::Damaged;
		}
		Words const name = text.substr(at, end - at);
		if (open.empty() && name != "sound") { // the oldest firmwares wrote their version, or <synth>, here
			why = name;
			return name == "firmwareVersion" || name == "synth" ? Kind::NotHere : Kind::Damaged;
		}
		for (at = end;;) { // its attributes
			at = text.find_first_not_of(kBlank, at);
			if (at == text.npos || text[at] == '/' || text[at] == '>') {
				break;
			}
			end = text.find_first_of(kEndOfName, at);
			if (end == text.npos || end == at || text[end] != '=') {
				return Kind::Damaged;
			}
			Words const attribute = text.substr(at, end - at);
			char const quote = end + 1 < text.size() ? text[end + 1] : '\0';
			at = quote == '"' || quote == '\'' ? text.find(quote, end + 2) : text.npos;
			if (at == text.npos) {
				return Kind::Damaged;
			}
			see(name, attribute, text.substr(end + 2, at - end - 2));
			at++;
		}
		if (at == text.npos) {
			return Kind::Damaged;
		}
		if (text[at] == '/') {
			if (!text.substr(at).starts_with("/>")) {
				return Kind::Damaged;
			}
			at += 2;
			done = open.empty();
		}
		else {
			at++;
			size_t const next = text.find('<', at);
			Words const inside = next == text.npos ? Words() : trimmed(text.substr(at, next - at));
			if (!inside.empty()) { // <name>value</name>
				if (open.empty()) {
					return Kind::Damaged;
				}
				see(open.back(), name, inside);
				open.push_back(name);
				at = next;
				continue;
			}
			open.push_back(name);
		}
		if (why.empty() && !isOneOf(kTags, name)) {
			why = name;
		}
	}
	if (!done) {
		return Kind::Damaged;
	}
	return hosted ? Kind::Hosted : why.empty() ? Kind::Plain : Kind::NotHere;
}

} // namespace deluq::board
