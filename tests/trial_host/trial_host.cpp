// The trial's small host: the built VST3 from outside. Every instance gets a preset as its state and notes, and its output is written as
// raw 32-bit words at the host's rate.
//   trial_host synth <DelugeSynth.vst3> <rate> <block> <seconds> <one|threads> <preset.xml> <notes> <out.raw> [<preset> <notes> <out> ...]
//   trial_host fx <DelugeFX.vst3> <rate> <block> <in.raw> <state.xml> <out.raw>
//   trial_host version <DeluQ.vst3> <expected>
// "threads" renders every instance on a thread of its own, all of them at once, as a host with several cores does.
// block: a size, or several with commas between ("64,700,1"), which the blocks then have in turn.
// notes: "tick length note velocity" a line, 96 ticks a beat; a tick may have a fraction. The transport runs from the first sample at
// 120 BPM, or at PT_BPM. PT_SAVE names a file for the state the first instance would save in a set; it can be given as a preset.
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_events/juce_events.h>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <sstream>
#include <thread>
#include <vector>

namespace {
double tempo() {
	char const* const bpm = std::getenv("PT_BPM");
	return bpm != nullptr ? std::atof(bpm) : 120.0;
}
struct Head final : juce::AudioPlayHead {
	double seconds = 0;
	double const bpm = tempo();
	juce::Optional<PositionInfo> getPosition() const override {
		PositionInfo p;
		p.setBpm(bpm);
		p.setIsPlaying(true);
		p.setPpqPosition(seconds * bpm / 60);
		p.setTimeInSeconds(seconds);
		p.setTimeSignature(TimeSignature{4, 4});
		return p;
	}
};
std::string slurp(char const* path) {
	std::ifstream in(path, std::ios::binary);
	return {std::istreambuf_iterator<char>(in), {}};
}
struct Event {
	int64_t at;
	juce::MidiMessage message;
};
struct Instance {
	std::unique_ptr<juce::AudioPluginInstance> plugin;
	Head head;
	std::vector<Event> events;
	std::vector<int32_t> out;
	juce::AudioBuffer<float> buffer;
	juce::MidiBuffer midi;
	size_t next = 0;
	double busy = 0;

	void block(int64_t at, int frames, double rate) {
		midi.clear();
		for (; next < events.size() && events[next].at < at + frames; next++) {
			midi.addEvent(events[next].message, (int)(events[next].at - at));
		}
		head.seconds = (double)at / rate;
		buffer.setSize(2, frames, false, false, true);
		buffer.clear();
		auto const before = std::chrono::steady_clock::now();
		plugin->processBlock(buffer, midi);
		busy += std::chrono::duration<double>(std::chrono::steady_clock::now() - before).count();
		for (int i = 0; i < frames; i++) {
			for (int c = 0; c < 2; c++) {
				out.push_back((int32_t)std::clamp((double)buffer.getSample(c, i) * 2147483648.0, -2147483648.0, 2147483647.0));
			}
		}
	}
};
juce::PluginDescription scan(juce::AudioPluginFormatManager& formats, char const* path) {
	juce::KnownPluginList list;
	juce::OwnedArray<juce::PluginDescription> found;
	for (auto* format : formats.getFormats()) {
		list.scanAndAddFile(path, false, found, *format);
	}
	if (found.isEmpty()) {
		std::fprintf(stderr, "%s isn't a plugin\n", path);
		std::exit(1);
	}
	return *found[0];
}
std::unique_ptr<juce::AudioPluginInstance> load(juce::AudioPluginFormatManager& formats, char const* path, double rate, int block,
                                                std::string const& state) {
	juce::String why;
	auto plugin = formats.createPluginInstance(scan(formats, path), rate, block, why);
	if (plugin == nullptr) {
		std::fprintf(stderr, "%s\n", why.toRawUTF8());
		std::exit(1);
	}
	juce::XmlElement root("VST3PluginState");
	juce::MemoryBlock raw(state.data(), state.size()), wrapped;
	root.createNewChildElement("IComponent")->addTextElement(raw.toBase64Encoding());
	juce::AudioProcessor::copyXmlToBinary(root, wrapped);
	plugin->setStateInformation(wrapped.getData(), (int)wrapped.getSize());
	juce::MessageManager::getInstance()->runDispatchLoopUntil(100);
	plugin->prepareToPlay(rate, block);
	return plugin;
}
} // namespace

int main(int argc, char** argv) {
	juce::ScopedJuceInitialiser_GUI juce;
	juce::AudioPluginFormatManager formats;
	formats.addDefaultFormats();
	std::string const mode = argc > 1 ? argv[1] : "";
	if (mode == "version" && argc == 4) {
		auto const version = scan(formats, argv[2]).version;
		if (version != argv[3]) {
			std::fprintf(stderr, "%s reports version %s, expected %s\n", argv[2], version.toRawUTF8(), argv[3]);
			return 1;
		}
		return 0;
	}
	if (mode == "fx" && argc == 8) {
		double const rate = std::atof(argv[3]);
		int const block = std::atoi(argv[4]);
		std::string const in = slurp(argv[5]);
		auto const* samples = (int32_t const*)in.data();
		int64_t const frames = (int64_t)in.size() / 8;
		auto plugin = load(formats, argv[2], rate, block, slurp(argv[6]));
		std::vector<int32_t> out;
		juce::AudioBuffer<float> buffer(std::max(2, std::max(plugin->getTotalNumInputChannels(), plugin->getTotalNumOutputChannels())), block);
		juce::MidiBuffer midi;
		Head head;
		plugin->setPlayHead(&head);
		for (int64_t at = 0; at + block <= frames; at += block) {
			buffer.clear();
			for (int i = 0; i < block; i++) {
				for (int c = 0; c < 2; c++) {
					buffer.setSample(c, i, (float)(samples[(at + i) * 2 + c] / 2147483648.0));
				}
			}
			head.seconds = (double)at / rate;
			plugin->processBlock(buffer, midi);
			for (int i = 0; i < block; i++) {
				for (int c = 0; c < 2; c++) {
					out.push_back((int32_t)std::clamp((double)buffer.getSample(c, i) * 2147483648.0, -2147483648.0, 2147483647.0));
				}
			}
		}
		std::fprintf(stderr, "latency %d samples\n", plugin->getLatencySamples());
		plugin->releaseResources();
		std::ofstream(argv[7], std::ios::binary).write((char const*)out.data(), (std::streamsize)(out.size() * 4));
		return 0;
	}
	if (mode != "synth" || argc < 10 || (argc - 7) % 3 != 0) {
		std::fprintf(stderr, "see the top of trial_host.cpp\n");
		return 2;
	}
	double const rate = std::atof(argv[3]), length = std::atof(argv[5]);
	std::vector<int> blocks;
	{
		std::istringstream sizes(argv[4]);
		for (std::string size; std::getline(sizes, size, ',');) {
			blocks.push_back(std::max(1, std::atoi(size.c_str())));
		}
	}
	int const block = *std::max_element(blocks.begin(), blocks.end());
	bool const threads = std::string(argv[6]) == "threads";
	std::vector<std::unique_ptr<Instance>> all;
	for (int a = 7; a + 2 < argc; a += 3) {
		auto one = std::make_unique<Instance>();
		one->plugin = load(formats, argv[2], rate, block, slurp(argv[a]));
		if (std::getenv("PT_AGAIN") != nullptr) { // as a saved set: the state read back from the plugin, given to a new one
			juce::MemoryBlock saved;
			one->plugin->getStateInformation(saved);
			auto next = load(formats, argv[2], rate, block, slurp(argv[a]));
			next->setStateInformation(saved.getData(), (int)saved.getSize());
			juce::MessageManager::getInstance()->runDispatchLoopUntil(100);
			next->prepareToPlay(rate, block);
			one->plugin->releaseResources();
			one->plugin = std::move(next);
		}
		if (char const* path = std::getenv("PT_SAVE"); path != nullptr && all.empty()) {
			juce::MemoryBlock saved, component;
			one->plugin->getStateInformation(saved);
			auto const root = juce::AudioProcessor::getXmlFromBinary(saved.getData(), (int)saved.getSize());
			if (root == nullptr || root->getChildByName("IComponent") == nullptr
			    || !component.fromBase64Encoding(root->getChildByName("IComponent")->getAllSubText())) {
				std::fprintf(stderr, "no state from the plugin\n");
				return 1;
			}
			std::ofstream(path, std::ios::binary).write((char const*)component.getData(), (std::streamsize)component.getSize());
		}
		one->plugin->setPlayHead(&one->head);
		one->buffer.setSize(2, block);
		std::ifstream notes(argv[a + 1]);
		double const perTick = rate * 60 / tempo() / 96;
		double tick, len;
		for (int note, velocity; notes >> tick >> len >> note >> velocity;) {
			one->events.push_back({std::llround(tick * perTick), juce::MidiMessage::noteOn(1, note, (juce::uint8)velocity)});
			one->events.push_back({std::llround((tick + len) * perTick), juce::MidiMessage::noteOff(1, note)});
		}
		std::stable_sort(one->events.begin(), one->events.end(), [](Event const& x, Event const& y) {
			return x.at != y.at ? x.at < y.at : x.message.isNoteOff() && !y.message.isNoteOff();
		});
		all.push_back(std::move(one));
	}
	int64_t const frames = (int64_t)(length * rate);
	if (threads) {
		std::atomic<int> ready{0};
		std::vector<std::thread> workers;
		for (auto& one : all) {
			workers.emplace_back([&] {
				ready++;
				while (ready < (int)all.size()) {
				}
				size_t turn = 0;
				for (int64_t at = 0; at < frames; at += blocks[turn++ % blocks.size()]) {
					one->block(at, blocks[turn % blocks.size()], rate);
				}
			});
		}
		for (auto& w : workers) {
			w.join();
		}
	}
	else {
		size_t turn = 0;
		for (int64_t at = 0; at < frames; at += blocks[turn++ % blocks.size()]) {
			for (auto& one : all) {
				one->block(at, blocks[turn % blocks.size()], rate);
			}
		}
	}
	for (size_t i = 0; i < all.size(); i++) {
		std::ofstream(argv[9 + 3 * i], std::ios::binary).write((char const*)all[i]->out.data(), (std::streamsize)(all[i]->out.size() * 4));
		std::fprintf(stderr, "instance %zu: latency %d samples, %.4f s of work for %.1f s\n", i, all[i]->plugin->getLatencySamples(),
		             all[i]->busy, length);
		all[i]->plugin->releaseResources();
	}
	return 0;
}
