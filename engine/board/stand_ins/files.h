#pragma once
#include <string>
#include <string_view>
/// What the firmware's XMLDeserializer reads next, for the set in use (per_plugin.h)
std::string_view& textToRead();
/// What its XMLSerializer has written since it was made or reset, for the set in use
std::string& writtenText();
