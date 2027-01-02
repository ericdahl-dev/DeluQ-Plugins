// voice.cpp's buffer, which the effects use too
#pragma once
#include "definitions_cxx.hpp"
#include "per_plugin.h"
PER_PLUGIN(SpareRenderingBuffer, int32_t[4][SSI_TX_BUFFER_NUM_SAMPLES]);
#define spareRenderingBuffer (per_plugin::own<SpareRenderingBuffer>())
