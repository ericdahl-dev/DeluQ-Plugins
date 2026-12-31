#include "DeluqPresetList.h"
#include "DeluqPresets.h"
#include <algorithm>
#include <array>
#include <utility>

namespace deluq {
namespace {
constexpr std::array<std::pair<std::string_view, std::string_view>, 6> kSynths{{
    {"fm1-8p", "FM1-8P"}, {"303", "303"}, {"mini", "MINI"}, {"drum", "DRUM"}, {"rxl", "RXL"}, {"m24", "M24"}}};

size_t synthOf(std::string_view xml) {
	constexpr std::string_view kAttribute = "hostedEngine=\"";
	size_t const at = xml.find(kAttribute);
	if (at == std::string_view::npos) {
		return kSynths.size();
	}
	std::string_view const rest = xml.substr(at + kAttribute.size());
	std::string_view const id = rest.substr(0, rest.find('"'));
	return size_t(std::ranges::find(kSynths, id, &std::pair<std::string_view, std::string_view>::first) - kSynths.begin());
}

std::vector<Preset> readAll() {
	std::vector<std::pair<size_t, Preset>> found;
	for (int i = 0; i < deluq_presets::namedResourceListSize; i++) {
		int size = 0;
		char const* const data = deluq_presets::getNamedResource(deluq_presets::namedResourceList[i], size);
		std::string_view const xml(data, size_t(size));
		size_t const synth = synthOf(xml);
		if (synth < kSynths.size()) {
			std::string name = deluq_presets::originalFilenames[i];
			name.erase(name.rfind('.'));
			found.push_back({synth, {std::string(kSynths[synth].second), std::move(name), xml}});
		}
	}
	std::ranges::sort(found, [](auto const& a, auto const& b) {
		return std::pair(a.first, std::string_view(a.second.name)) < std::pair(b.first, std::string_view(b.second.name));
	});
	std::vector<Preset> all;
	for (auto& [synth, preset] : found) {
		all.push_back(std::move(preset));
	}
	return all;
}
} // namespace

std::vector<Preset> const& presets() {
	static std::vector<Preset> const all = readAll();
	return all;
}

Range presetsOf(int synth) {
	auto const [from, to] = std::ranges::equal_range(presets(), size_t(synth), {}, [](Preset const& preset) {
		return size_t(std::ranges::find(kSynths, preset.synth, &std::pair<std::string_view, std::string_view>::second) - kSynths.begin());
	});
	return {int(from - presets().begin()), int(to - from)};
}

int firstOf(int synth) {
	return synth == 0 ? int(&firstPreset() - presets().data()) : presetsOf(synth).first;
}

Preset const& firstPreset() {
	auto const at = std::ranges::find(presets(), std::string("T17 SOUNDTRACK"), &Preset::name);
	return at == presets().end() ? presets().front() : *at;
}

} // namespace deluq
