#include "per_plugin.h"
#include "memory/general_memory_allocator.h"
#include "memory/memory_allocator_interface.h"
#include <bit>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace per_plugin {

namespace {
constexpr std::align_val_t kAligned{64};
struct Kinds {
	struct One {
		size_t offset;
		void (*make)(void*);
		void (*unmake)(void*);
	};
	std::vector<One> all;
	size_t size = (sizeof(Memory) + 63) & ~size_t(63);
};
Kinds& kinds() { // filled before main() and only read after it
	static Kinds some;
	return some;
}
} // namespace

size_t addKind(size_t size, void (*make)(void*), void (*unmake)(void*)) {
	auto& some = kinds();
	size_t const offset = some.size;
	some.all.push_back({offset, make, unmake});
	some.size += size; // a multiple of 64, as Held is aligned so
	return offset;
}

Set::Set() : bytes_(static_cast<std::byte*>(::operator new(kinds().size, kAligned))) {
	std::memset(bytes_, 0, kinds().size); // as a global variable without a first value
	new (bytes_) Memory;
	Use const use(*this);
	for (auto const& one : kinds().all) {
		one.make(bytes_ + one.offset);
	}
}
Set::~Set() {
	{
		Use const use(*this);
		for (size_t i = kinds().all.size(); i > 0; i--) {
			kinds().all[i - 1].unmake(bytes_ + kinds().all[i - 1].offset);
		}
		memory().~Memory();
	}
	::operator delete(bytes_, kAligned);
}

Memory::Memory() : bytes_(static_cast<std::byte*>(::operator new(kSize, kAligned))) {
	std::memset(bytes_, 0, kSize); // here and not at the first use, which the audio thread may make
}
Memory::~Memory() {
	::operator delete(bytes_, kAligned);
}
// Pieces of a power of two, kept by size once they are given back. A piece's size stands before it.
void* Memory::take(size_t size) {
	int const order = std::bit_width(size + kEdge - 1);
	if (order >= 32) {
		return nullptr;
	}
	std::byte* piece;
	if (free_[order] != nullptr) {
		piece = reinterpret_cast<std::byte*>(free_[order]) - kEdge;
		free_[order] = free_[order]->next;
	}
	else {
		size_t const whole = size_t(1) << (order < 7 ? 7 : order);
		if (whole > kSize - used_) {
			return nullptr;
		}
		piece = bytes_ + used_;
		used_ += whole;
	}
	*reinterpret_cast<int*>(piece) = order;
	return piece + kEdge;
}
void Memory::give(void* address) {
	if (address != nullptr) {
		int const order = *reinterpret_cast<int*>(static_cast<std::byte*>(address) - kEdge);
		free_[order] = new (address) Free{free_[order]};
	}
}
size_t Memory::sizeOf(void* address) {
	return (size_t(1) << *reinterpret_cast<int*>(static_cast<std::byte*>(address) - kEdge)) - kEdge;
}

void notHere(char const* what) {
	std::fprintf(stderr, "The board's engine asked for what this build hasn't: %s\n", what);
	std::abort();
}

} // namespace per_plugin

using per_plugin::memory;

// ---- the firmware's ways to its memory
void* GeneralMemoryAllocator::alloc(uint32_t size, bool, bool makeStealable, void*) {
	if (makeStealable) {
		per_plugin::notHere("memory for samples");
	}
	return memory().take(size);
}
void GeneralMemoryAllocator::dealloc(void* address) {
	memory().give(address);
}
uint32_t GeneralMemoryAllocator::getAllocatedSize(void* address) {
	return uint32_t(per_plugin::Memory::sizeOf(address));
}
void* allocMaxSpeed(uint32_t size, void*) {
	return memory().take(size);
}
void* allocLowSpeed(uint32_t size, void*) {
	return memory().take(size);
}
extern "C" void* delugeAlloc(unsigned int size, bool) {
	return memory().take(size);
}
extern "C" void delugeDealloc(void* address) {
	memory().give(address);
}
extern "C" void freezeWithError(char const* message) {
	per_plugin::notHere(message); // the Deluge stops and shows the code
}
