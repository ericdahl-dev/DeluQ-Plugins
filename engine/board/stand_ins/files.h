#pragma once
#include <string_view>
/// What the firmware's XMLDeserializer reads next, for the set in use (per_plugin.h)
std::string_view& textToRead();
