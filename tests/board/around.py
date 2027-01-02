#!/usr/bin/env python3
"""One sound for each thing around a synth: plain sounds with one setting changed.

A hosted synth has its own filter, envelopes and voices, so the Deluge's only act on the Deluge's own synths: PLAIN, a saw that starts at the
same phase with each note, stands for those. DeluQ the plugin has no such synths; play_plugin.sh says what plays them. What comes after the
voices (effects, EQ, delay, compressor, pan, volume) is changed on a hosted synth, A02 ACID, which is the same on both sides, and the effects
that the Deluge's synths use otherwise on PLAIN too.
"""
import re

OFF, MIDDLE, FULL = "0x80000000", "0x00000000", "0x7FFFFFFF"
QUARTER, THREE_QUARTERS = "0xC0000000", "0x40000000"  # of the way from the bottom to the top

PLAIN = f"""<?xml version="1.0" encoding="UTF-8"?>
<sound
	firmwareVersion="c1.4.0"
	earliestCompatibleFirmware="4.1.0-alpha"
	polyphonic="poly"
	voicePriority="1"
	mode="subtractive"
	lpfMode="24dB"
	modFXType="none">
	<osc1 type="saw" transpose="0" cents="0" retrigPhase="0" />
	<osc2 type="square" transpose="0" cents="0" retrigPhase="0" />
	<unison num="1" detune="8" />
	<defaultParams
		portamento="{OFF}"
		oscAVolume="{FULL}"
		oscBVolume="{OFF}"
		noiseVolume="{OFF}"
		volume="0x4CCCCCA8"
		pan="{MIDDLE}"
		lpfFrequency="{FULL}"
		lpfResonance="{OFF}"
		hpfFrequency="{OFF}"
		hpfResonance="{OFF}"
		modFXDepth="{OFF}"
		delayFeedback="{OFF}"
		reverbAmount="{OFF}"
		sampleRateReduction="{OFF}"
		bitCrush="{OFF}"
		waveFold="{OFF}">
		<envelope1 attack="{OFF}" decay="0xE6666654" sustain="{FULL}" release="{OFF}" />
	</defaultParams>
</sound>
"""


def changed(text, sound=None, params=None, tags="", cables="", envelope1=None):
    """The preset with other attributes of <sound> and of <defaultParams>, more tags in <sound>, patch cables, another envelope 1."""
    def put(part, attributes):
        for name, value in (attributes or {}).items():
            part, count = re.subn(rf'\b{name}="[^"]*"', f'{name}="{value}"', part)
            if not count:
                part += f'\n\t{name}="{value}"'
        return part

    head, attributes, rest = re.fullmatch(r"(.*<sound\b)([^>]*)(>.*)", text, re.S).groups()
    text = head + put(attributes, sound) + rest
    before, attributes, inside, after = re.fullmatch(
        r"(.*)<defaultParams\b([^>]*)>(.*)</defaultParams>(.*)", text, re.S
    ).groups()
    if envelope1:
        inside = re.sub(r"<envelope1\b([^/]*)/>", lambda found: f"<envelope1 {put(found.group(1), envelope1)} />", inside)
    if cables:
        inside += f"\t<patchCables>\n{cables}\t\t</patchCables>\n\t"
    for tag in re.findall(r"<(\w+)", tags):  # instead of the one that is there
        before = re.sub(rf"\t<{tag}\b[^/]*/>\n", "", before)
    return f"{before}{tags}\n\t<defaultParams{put(attributes, params)}>{inside}</defaultParams>{after}"


def cable(source, destination, amount="0x20000000"):
    return f'\t\t\t<patchCable source="{source}" destination="{destination}" amount="{amount}" />\n'


def arpeggiator(level=0, **more):
    """`level`: how long a step is, as a preset counts it: 6 is half a beat, 0 is free of the song."""
    settings = {"arpMode": "arp", "noteMode": "up", "octaveMode": "up", "numOctaves": 2, "syncLevel": level, **more}
    return f"\t<arpeggiator {' '.join(f'{name}=\"{value}\"' for name, value in settings.items())} />\n"


def for_a_clip(tag):
    """A clip counts the arpeggiator's sync from the song's own resolution, a preset in Deluge note lengths (inputTickMagnitude 2)."""
    return re.sub(r'syncLevel="(\d+)"', lambda found: f'syncLevel="{max(0, int(found.group(1)) - 1)}"', tag)


FX = {"modFXRate": "0x10000000", "modFXDepth": "0x20000000", "modFXFeedback": "0x10000000", "modFXOffset": MIDDLE}
DELAY = {"delayRate": MIDDLE, "delayFeedback": "0xE0000000"}  # more than about this, and the repeats grow
LOW_PASS = {"lpfFrequency": "0x08000000", "lpfResonance": "0x10000000"}
HIGH_PASS = {"hpfFrequency": "0x00000000", "hpfResonance": "0xE0000000"}
ENVELOPE = {"attack": "0xD0000000", "decay": "0xF0000000", "sustain": "0x10000000", "release": "0xE0000000"}


def around_any_synth():
    """(name, changes) for what comes after the voices, and for the arpeggiator before them."""
    yield "volume", {"params": {"volume": "0x20000000"}}
    yield "pan", {"params": {"pan": "0x30000000"}}
    yield "width-narrow", {"sound": {"stereoWidth": "-25"}, "params": {"pan": "0x30000000"}}
    yield "width-wide", {"sound": {"stereoWidth": "25"}, "params": {"pan": "0x30000000"}}
    yield "eq-bass", {"params": {}, "eq": {"bass": "0x30000000"}}
    yield "eq-treble", {"params": {}, "eq": {"treble": "0xD0000000"}}
    yield "eq-both", {"params": {}, "eq": {"bass": "0xD0000000", "treble": "0x30000000", "bassFrequency": "0x10000000", "trebleFrequency": "0xF0000000"}}
    for kind in ("flanger", "chorus", "StereoChorus", "phaser", "TapeWarble", "dimension", "grainFX", "trio"):
        yield f"fx-{kind}", {"sound": {"modFXType": kind}, "params": FX}
    yield "delay", {"tags": '\t<delay pingPong="0" analog="0" syncLevel="0" />\n', "params": DELAY}
    yield "delay-pingpong", {"tags": '\t<delay pingPong="1" analog="0" syncLevel="0" />\n', "params": DELAY}
    yield "delay-analog", {"tags": '\t<delay pingPong="0" analog="1" syncLevel="0" />\n', "params": DELAY}
    yield "delay-synced", {"tags": '\t<delay pingPong="1" analog="0" syncLevel="7" />\n', "params": DELAY}
    yield "decimation", {"params": {"sampleRateReduction": "0x10000000"}}
    yield "bitcrush", {"params": {"bitCrush": "0x10000000"}}
    yield "smooth-decimation", {"sound": {"distortionMode": "smooth"}, "params": {"sampleRateReduction": "0x10000000"}}
    yield "smooth-bitcrush", {"sound": {"distortionMode": "smooth"}, "params": {"bitCrush": "0x10000000"}}
    yield "compressor", {
        "tags": '\t<audioCompressor attack="10000000" release="100000000" thresh="1073741824" ratio="1073741824" compHPF="0" compBlend="2147483647" />\n',
        "params": {"compressorThreshold": "0x40000000"},
    }
    yield "cable-lfo1-volume", {"tags": LFO1.format("sine", 0), "params": {"lfo1Rate": "0x10000000"}, "cables": cable("lfo1", "volumePostFX")}
    yield "cable-lfo1-synced-volume", {"tags": LFO1.format("triangle", 4), "cables": cable("lfo1", "volumePostFX")}
    yield "cable-lfo3-delay", {"params": {**DELAY, "lfo3Rate": "0x10000000"}, "cables": cable("lfo3", "delayRate")}
    yield "arp-synced", {"tags": arpeggiator(6), "params": {"arpeggiatorGate": MIDDLE}}
    yield "arp-synced-16ths", {"tags": arpeggiator(7), "params": {"arpeggiatorGate": MIDDLE}}
    yield "arp-free", {"tags": arpeggiator(), "params": {"arpeggiatorGate": MIDDLE, "arpeggiatorRate": "0x10000000"}}


LFO1 = '\t<lfo1 type="{}" syncLevel="{}" />\n'


def around_the_deluges():
    """(name, changes) for what is in the Deluge's own voices."""
    yield "plain", {}
    for kind in ("12dB", "24dB", "24dBDrive", "SVF_Band", "SVF_Notch", "LPG"):
        yield f"lpf-{kind}", {"sound": {"lpfMode": kind}, "params": LOW_PASS}
    yield "lpf-drive-open", {"sound": {"lpfMode": "24dBDrive"}}
    yield "lpf-SVF_Band-morph", {"sound": {"lpfMode": "SVF_Band"}, "params": {**LOW_PASS, "lpfMorph": MIDDLE}}
    for kind in ("HPLadder", "SVF_Band", "SVF_Notch"):
        yield f"hpf-{kind}", {"sound": {"hpfMode": kind}, "params": HIGH_PASS}
    for route in ("H2L", "L2H", "PARA"):
        yield f"route-{route}", {"sound": {"hpfMode": "HPLadder", "filterRoute": route}, "params": {**LOW_PASS, **HIGH_PASS}}
    yield "envelope-adsr", {"envelope1": ENVELOPE}
    for mode in ("ahd", "ar", "mpe"):
        yield f"envelope-{mode}", {"tags": f'\t<envelope1Settings mode="{mode}" />\n', "envelope1": ENVELOPE}
    yield "envelope-curve-0", {"tags": '\t<envelope1Settings mode="adsr" curve="0" />\n', "envelope1": ENVELOPE}
    yield "envelope-curve-back", {"tags": '\t<envelope1Settings mode="adsr" curve="-30" />\n', "envelope1": ENVELOPE}
    for shape in ("sine", "triangle", "square", "saw", "sah", "rwalk", "warbler"):
        yield f"lfo2-{shape}-pitch", {
            "tags": f'\t<lfo2 type="{shape}" syncLevel="0" />\n',
            "params": {"lfo2Rate": "0x10000000"},
            "cables": cable("lfo2", "pitch", "0x04000000"),
        }
    yield "lfo1-filter", {"tags": LFO1.format("sine", 0), "params": {**LOW_PASS, "lfo1Rate": "0x10000000"}, "cables": cable("lfo1", "lpfFrequency")}
    yield "cable-velocity-volume", {"cables": cable("velocity", "volume", "0x3FFFFFE8")}
    yield "cable-note-filter", {"params": LOW_PASS, "cables": cable("note", "lpfFrequency")}
    yield "cable-envelope2-filter", {"params": LOW_PASS, "cables": cable("envelope2", "lpfFrequency")}
    yield "cable-envelope2-pitch", {"cables": cable("envelope2", "pitch", "0x08000000")}
    yield "cable-velocity-pan", {"cables": cable("velocity", "pan")}
    yield "cable-depth", {
        "params": {"lfo2Rate": "0x10000000"},
        "cables": '\t\t\t<patchCable source="lfo2" destination="pitch" amount="0x04000000"><depthControlledBy>'
        '<patchCable source="velocity" amount="0x20000000" /></depthControlledBy></patchCable>\n',
    }
    yield "saturation-legacy", {"sound": {"clippingAmount": "6"}}
    yield "saturation-smooth", {"sound": {"distortionMode": "smooth"}, "params": {"saturation": "0x10000000"}}
    yield "wavefold", {"params": {"waveFold": "0x10000000"}}
    yield "portamento", {"sound": {"polyphonic": "mono"}, "params": {"portamento": "0xF0000000"}}
    yield "unison", {"tags": '\t<unison num="4" detune="10" spread="20" />\n'}


def equalizer(values):
    """The EQ's knobs are a tag of their own in <defaultParams>."""
    return f"\t<equalizer {' '.join(f'{name}=\"{value}\"' for name, value in values.items())} />\n\t"


def sounds_around(acid):
    """(name, preset) of every sound here; `acid` is the text of A02 ACID."""
    for label, text, changes in (
        *(("acid", acid, change) for change in around_any_synth()),
        *(("plain", PLAIN, change) for change in around_the_deluges()),
        *(("plain", PLAIN, change) for change in around_any_synth()),
    ):
        name, how = changes
        how = dict(how)
        eq = how.pop("eq", None)
        preset = changed(text, **how)
        if eq:
            preset = preset.replace("</defaultParams>", equalizer(eq) + "</defaultParams>")
        yield f"{label}-{name}", preset
