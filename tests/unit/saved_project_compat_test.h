#pragma once

#include <catch2/catch_test_macros.hpp>
#include <filesystem>
#include <fstream>
#include <juce_audio_processors/juce_audio_processors.h>
#include <memory>
#include <set>
#include <string>

// What saved DAW projects depend on. Adding parameters is fine; removing or renaming one, or changing the root tag or
// version, breaks projects that already exist.

/// Every ID listed in the fixture must still be a parameter of the plugin.
inline void requireParameterIdsKept(juce::AudioProcessor& processor, const char* fixtureName) {
	std::set<std::string> current;
	for (auto* param : processor.getParameters()) {
		if (auto* withId = dynamic_cast<juce::AudioProcessorParameterWithID*>(param)) {
			current.insert(withId->paramID.toStdString());
		}
	}
	std::ifstream in(std::filesystem::path(DELUGE_VST_FIXTURES_DIR) / fixtureName);
	REQUIRE(in.good());
	int listed = 0;
	for (std::string id; in >> id; ++listed) {
		INFO("parameter " << id);
		CHECK(current.contains(id));
	}
	REQUIRE(listed > 0);
}

inline std::unique_ptr<juce::XmlElement> requireStateRoot(juce::AudioProcessor& processor, const char* tag) {
	juce::MemoryBlock state;
	processor.getStateInformation(state);
	auto root = juce::parseXML(state.toString());
	REQUIRE(root != nullptr);
	CHECK(root->getTagName() == tag);
	CHECK(root->getIntAttribute("version") == 1);
	return root;
}
