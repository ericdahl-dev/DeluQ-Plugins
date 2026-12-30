// FM1-8P's no-sound gate (engine/hosted/gate) in the plugin's own build: 32 factory tones, the hashes of the engine's own tree.
extern "C" {
#include "hosted/gate/fm18p_gate.h"
}
#include "hosted/gate/fm18p_gate_expected.h"
#include "fm18p_factory_tones.h"
#include <cstdio>
#include <initializer_list>

int main() {
	static fm_engine engine;
	int wrong = 0;
	for (int i = 0; i < 32; i++) {
		uint8_t bytes[PATCH_REC_BYTES];
		store_patch patch;
		uint32_t const n = fm18p_gate_unhex(fm18p_factory_tones[i], bytes, sizeof bytes);
		if (n == 0 || store_decode(bytes, n, &patch) != 0) {
			std::printf("tone %d isn't a record\n", i);
			return 1;
		}
		for (uint32_t block : {1u, 61u, 64u, 128u}) {
			int32_t peak = 0;
			bool const same = fm18p_gate_play(&engine, &patch, block, &peak) == fm18p_gate_expected[i].hash;
			wrong += same ? 0 : 1;
		}
	}
	std::printf("32 tones at 4 block sizes: %d of 128 differ; sizeof(fm_engine) %zu, sizeof(void*) %zu\n", wrong, sizeof engine, sizeof(void*));
	return wrong != 0;
}
