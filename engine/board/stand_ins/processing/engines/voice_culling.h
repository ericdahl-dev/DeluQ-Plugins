// In place of the firmware's: see audio_engine.h here
#pragma once
#include "per_plugin.h"
namespace AudioEngine {
PER_PLUGIN(BypassCulling, bool);
inline constexpr per_plugin::Variable<BypassCulling> bypassCulling;
} // namespace AudioEngine
