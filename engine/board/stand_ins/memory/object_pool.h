// In place of the firmware's: a pool that keeps nothing, as a sound's own memory (per_plugin.h) is a pool already
#pragma once
#include <memory>
#include <utility>

namespace deluge::memory {
template <typename T, template <typename> typename Alloc = std::allocator>
class ObjectPool {
public:
	using value_type = T;
	static void recycle(T* object) {
		object->~T();
		Alloc<T>().deallocate(object, 1);
	}
	using pointer_type = std::unique_ptr<T, decltype(&recycle)>;
	static ObjectPool get() { return {}; }
	template <typename... Args>
	[[nodiscard]] pointer_type acquire(Args&&... args) {
		return {new (Alloc<T>().allocate(1)) T(std::forward<Args>(args)...), &recycle};
	}
};
} // namespace deluge::memory
