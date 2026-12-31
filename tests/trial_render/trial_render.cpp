// The trial's offline host of the plugin's engine, without the plugin around it: a preset and notes in, the sound's own output, its
// reverb send and the reverb's return out, as raw 32-bit words, so that they can be set beside a render by DeluQ.
//   trial_render <preset.xml> <notes> <windows.txt | frames a window> <out folder> [seconds] [reverb: model room damp width hpf lpf]
// notes: a line per note, "tick length note velocity", 96 ticks a beat, 120 BPM. windows.txt: a line per render as DeluQ cut it,
// "frames tick", the tick the last one played before that render; a number instead renders windows of that many frames.
#include "host_shim/engine_context.h"
#include "host_shim/memory_shim.h"
#include "host_shim/model/song/song.h"
#include "host_shim/model_stack_storage.h"
#include "host_shim/vst_sound.h"
#include "host_shim/xml_memory_io.h"
#include "modulation/params/param_manager.h"
#include "modulation/params/param_set.h"
#include "modulation/patch/patch_cable_set.h"
#include <array>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
#include <sstream>
#include <string>
#include <vector>

using namespace deluge::vst;

namespace {
struct Note {
	int64_t tick, length;
	int note, velocity;
};
struct Window {
	size_t frames;
	int64_t tick;
};
} // namespace

int main(int argc, char** argv) {
	if (argc < 5) {
		std::cerr << "trial_render <preset.xml> <notes> <windows.txt | frames> <out folder> [seconds] [model room damp width hpf lpf]\n";
		return 2;
	}
	std::ifstream in(argv[1], std::ios::binary);
	std::string const xml{std::istreambuf_iterator<char>(in), {}};
	std::vector<Note> notes;
	std::ifstream notesIn(argv[2]);
	for (Note n; notesIn >> n.tick >> n.length >> n.note >> n.velocity;) {
		notes.push_back(n);
	}
	constexpr double kSamplesPerTick = 44100.0 * 60 / 120 / 96;
	std::vector<Window> windows;
	if (int const fixed = std::atoi(argv[3]); fixed > 0) {
		double const seconds = argc > 5 ? std::atof(argv[5]) : 10;
		for (int64_t at = 0; at < seconds * 44100; at += fixed) {
			windows.push_back({(size_t)fixed, (int64_t)(at / kSamplesPerTick)});
		}
	}
	else {
		std::ifstream w(argv[3]);
		for (Window x; w >> x.frames >> x.tick;) {
			windows.push_back(x);
		}
	}

	auto ctx = std::make_unique<EngineContext>();
	ScopedEngineContext scope(*ctx);
	Song& song = ctx->firmwareSong();
	auto sound = std::make_unique<VstSound>();
	ParamManagerForTimeline pm;
	auto const loaded = loadSoundPatchFromXml(xml, *ctx, *sound, pm);
	if (loaded.error != Error::NONE) {
		std::cerr << "the preset didn't load\n";
		return 1;
	}
	for (auto const& w : loaded.warnings) {
		std::cerr << "warning: " << w << "\n";
	}
	sound->prepare();
	ctx->transport.setBpm(120);
	ctx->transport.isPlaying = true;
	if (argc > 11) {
		ctx->reverb.setModel((deluge::dsp::Reverb::Model)std::atoi(argv[6]));
		ctx->reverb.setRoomSize((float)std::atof(argv[7]));
		ctx->reverb.setDamping((float)std::atof(argv[8]));
		ctx->reverb.setWidth((float)std::atof(argv[9]));
		ctx->reverb.setHPF((float)std::atof(argv[10]));
		ctx->reverb.setLPF((float)std::atof(argv[11]));
	}

	std::string const dir = argv[4];
	std::ofstream track(dir + "/track.raw", std::ios::binary), send(dir + "/send.raw", std::ios::binary),
	    ret(dir + "/return.raw", std::ios::binary);
	ModelStackStorage storage;
	auto* ms = setupModelStackWithThreeMainThingsButNoNoteRow(storage.raw(), &song, sound.get(), nullptr, &pm);
	if (char const* late = std::getenv("PT_LATE")) { // the sound was made this many samples before the start: free-running LFOs have moved on
		ctx->audioSampleTimer = (uint32_t)std::atoll(late);
	}
	constexpr int16_t zeroMpe[3] = {0, 0, 0};
	int64_t done = -1;
	double seconds = 0;
	// PT_STARTS: the render each note started in, as DeluQ played it ("window note velocity"; it may spread a chord over several renders)
	std::vector<std::array<int, 3>> starts;
	if (char const* path = std::getenv("PT_STARTS")) {
		std::ifstream s(path);
		for (std::array<int, 3> x; s >> x[0] >> x[1] >> x[2];) {
			starts.push_back(x);
		}
	}
	std::ifstream sent;
	if (char const* path = std::getenv("PT_SEND")) {
		sent.open(path, std::ios::binary);
	}
	else {
		sent.setstate(std::ios::failbit);
	}
	int windowNumber = -1;
	for (Window const& w : windows) {
		windowNumber++;
		for (; done < w.tick; done++) {
			int64_t const tick = done + 1;
			for (Note const& n : notes) {
				if (n.tick + n.length == tick) {
					sound->noteOff(ms, n.note);
				}
			}
			for (Note const& n : notes) {
				if (n.tick == tick && starts.empty()) {
					RtAllocGuard const noMemoryNow;
					sound->noteOn(ms, n.note, zeroMpe, 0, 0, 0, n.velocity, 16);
				}
			}
			if (sound->arpSettings.mode != ArpMode::OFF && sound->arpSettings.syncLevel != SYNC_LEVEL_NONE
			    && sound->arpeggiator.hasAnyInputNotesActive()) {
				sound->doTickForwardForArp(ms, (uint32_t)tick);
				sound->reassessRenderSkippingStatus(ms->addSoundFlags());
			}
		}
		for (auto const& s : starts) {
			if (s[0] == windowNumber) {
				sound->noteOn(ms, s[1], zeroMpe, 0, 0, 0, s[2], 16);
			}
		}
		std::span<StereoSample> out(ctx->renderingMemory.data(), w.frames);
		std::fill(out.begin(), out.end(), StereoSample{0, 0});
		std::fill_n(ctx->reverbMemory.begin(), w.frames, 0);
		auto const before = std::chrono::steady_clock::now();
		{
			RtAllocGuard const noMemoryNow;
			for (auto const& voice : sound->voices()) { // as SynthProcessor.cpp: a voice sounds from the render its note starts in
				voice->justCreated = true;
			}
			sound->render(ms, out, ctx->reverbMemory.data(), 0);
		}
		seconds += std::chrono::duration<double>(std::chrono::steady_clock::now() - before).count();
		track.write((char const*)out.data(), (std::streamsize)out.size_bytes());
		if (sent) { // PT_SEND: what the reverb gets, in place of this engine's own send
			sent.read((char*)ctx->reverbMemory.data(), (std::streamsize)(w.frames * 4));
		}
		send.write((char const*)ctx->reverbMemory.data(), (std::streamsize)(w.frames * 4));
		std::fill(out.begin(), out.end(), StereoSample{0, 0});
		// As DeluQ gives the return, with no ducking.
		ctx->reverb.setPanLevels(1 << 29, 1 << 29);
		ctx->reverb.process(std::span<int32_t>(ctx->reverbMemory.data(), w.frames), out);
		ret.write((char const*)out.data(), (std::streamsize)out.size_bytes());
		ctx->audioSampleTimer += (uint32_t)w.frames;
	}
	std::fprintf(stderr, "sound render: %.4f s, non-fatal engine errors %llu, memory taken or freed in notes and renders %llu\n", seconds,
	             (unsigned long long)ctx->nonFatalErrorCount.load(),
	             (unsigned long long)(getRtAllocViolationCount() + getRtDeallocViolationCount()));
	sound->killAllVoices();
	sound.reset();
	return 0;
}
