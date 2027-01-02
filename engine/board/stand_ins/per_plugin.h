// The firmware keeps what a synth works with in global variables, as there is one Deluge. Here each sound that plays has a set of them of
// its own, and the thread that works on it says which (Use). A patch turns such a variable into a tag, which says its type and its first
// value, and its name into own<Tag>(). Nothing in here waits or takes memory but the making of a set.
#pragma once
#include <cstddef>
#include <cstdint>
#include <memory>
#include <new>

namespace per_plugin {

/// The set that this thread works on
inline thread_local constinit std::byte* current = nullptr;

/// Before main(): a place in every set
size_t addKind(size_t size, void (*make)(void*), void (*unmake)(void*));

template <typename Tag>
struct Place {
	using Held = typename Tag::Held;
	static void make(void* at) { new (at) Held; }
	static void unmake(void* at) { static_cast<Held*>(at)->~Held(); }
	static inline size_t const offset = addKind(sizeof(Held), make, unmake);
};

template <typename Tag>
[[gnu::always_inline]] inline auto& own() {
	return std::launder(reinterpret_cast<typename Tag::Held*>(current + Place<Tag>::offset))->value;
}

#define PER_PLUGIN(Tag, Type, ...)                                                                                                         \
	struct Tag {                                                                                                                           \
		using Value = Type;                                                                                                                \
		struct alignas(64) Held {                                                                                                          \
			Value value{__VA_ARGS__};                                                                                                      \
		};                                                                                                                                 \
	}

/// For a variable that others name with its namespace: an object that stands for this thread's
template <typename Tag>
struct Variable {
	using Value = typename Tag::Value;
	constexpr Variable() = default;
	Variable(Variable const&) = delete;
	operator Value&() const { return own<Tag>(); }
	Value operator=(Value value) const { return own<Tag>() = value; }
	Value operator=(Variable const& other) const { return own<Tag>() = static_cast<Value&>(other); }
	Value operator++(int) const { return own<Tag>()++; }
};

/// A set, with the memory that the engine takes from while it plays (memory.cpp)
class Set {
public:
	Set();
	~Set();
	Set(Set const&) = delete;
	Set& operator=(Set const&) = delete;

private:
	friend class Use;
	std::byte* bytes_;
};

/// This thread works on that set until the end of the scope
class Use {
public:
	explicit Use(Set& set) : before_(current) { current = set.bytes_; }
	~Use() { current = before_; }
	Use(Use const&) = delete;
	Use& operator=(Use const&) = delete;

private:
	std::byte* before_;
};

/// The engine's own memory for a set: taken whole when the set is made, so that what the engine takes and gives back while it plays is a
/// few steps and never the computer's allocator. Stands at a set's start.
class Memory {
public:
	Memory();
	~Memory();
	/// Null when there is no more, which the engine expects
	void* take(size_t size);
	void give(void* address);
	static size_t sizeOf(void* address);

private:
	static constexpr size_t kSize = 8 << 20, kEdge = 64;
	struct Free {
		Free* next;
	};
	std::byte* bytes_;
	size_t used_ = 0;
	Free* free_[32]{};
};
[[gnu::always_inline]] inline Memory& memory() {
	return *reinterpret_cast<Memory*>(current);
}

/// What the engine reaches only for something that this build hasn't. It ends the program: a sound that goes on without it would pass for
/// the board's.
[[noreturn]] void notHere(char const* what);

} // namespace per_plugin
