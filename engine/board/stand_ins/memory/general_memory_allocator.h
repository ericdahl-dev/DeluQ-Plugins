// In place of the firmware's: the same calls, for a sound's own memory (per_plugin.h). A piece never grows or shrinks where it is; the
// engine then takes another.
#pragma once
#include "definitions_cxx.hpp"
#include "memory/stealable.h"
#include "util/exceptions.h"
#include <concepts>
#include <cstdint>

#define MEMORY_REGION_STEALABLE 0
#define MEMORY_REGION_INTERNAL 1
#define MEMORY_REGION_EXTERNAL 2
#define MEMORY_REGION_EXTERNAL_SMALL 3
#define MEMORY_REGION_INTERNAL_SMALL 4

class GeneralMemoryAllocator {
public:
	static GeneralMemoryAllocator get() { return {}; }
	void* alloc(uint32_t requiredSize, bool mayUseOnChipRam, bool makeStealable, void* thingNotToStealFrom);
	void* allocMaxSpeed(uint32_t size, void* = nullptr) { return alloc(size, true, false, nullptr); }
	void* allocLowSpeed(uint32_t size, void* = nullptr) { return alloc(size, false, false, nullptr); }
	void* allocExternal(uint32_t size) { return alloc(size, false, false, nullptr); }
	void* allocInternal(uint32_t size) { return alloc(size, true, false, nullptr); }
	template <std::derived_from<Stealable> T>
	void* allocStealable(uint32_t size = sizeof(T), void* = nullptr) {
		return alloc(size, false, true, nullptr);
	}
	void dealloc(void* address);
	void deallocExternal(void* address) { dealloc(address); }
	uint32_t getAllocatedSize(void* address);
	uint32_t shortenRight(void* address, uint32_t) { return getAllocatedSize(address); }
	uint32_t shortenLeft(void*, uint32_t, uint32_t = 0) { return 0; }
	void extend(void*, uint32_t, uint32_t, uint32_t* left, uint32_t* right, void* = nullptr) { *left = *right = 0; }
	uint32_t extendRightAsMuchAsEasilyPossible(void* address) { return getAllocatedSize(address); }
	int32_t getRegion(void*) { return MEMORY_REGION_EXTERNAL; }
	void checkStack(char const*) {}
	void putStealableInQueue(Stealable*, StealableQueue) {}
	void putStealableInAppropriateQueue(Stealable*) {}
};

extern "C" {
void* delugeAlloc(unsigned int requiredSize, bool mayUseOnChipRam = true);
void delugeDealloc(void* address);
}
