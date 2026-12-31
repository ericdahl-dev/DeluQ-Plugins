#pragma once

#include <atomic>
#include <memory>
#include <utility>

namespace deluge::vst {

/// Hands parsed presets from a non-realtime thread to the audio thread and brings the used ones back for destruction.
///
/// - publish() and reclaim() destroy presets, so call them off the audio thread only.
/// - applyPending() is wait-free apart from the retire push: no locks, allocations or destruction.
/// - Only the newest published preset is kept; publishing again destroys one that was never applied.
///
/// State needs a `State* nextRetired` member, and a destructor that is safe to run on any non-realtime thread.
template <typename State>
class PresetHandoff {
public:
	PresetHandoff() = default;
	~PresetHandoff() { clear(); }
	PresetHandoff(const PresetHandoff&) = delete;
	PresetHandoff& operator=(const PresetHandoff&) = delete;

	void publish(std::unique_ptr<State> preset) {
		std::unique_ptr<State> replaced(pending_.exchange(preset.release(), std::memory_order_acq_rel));
	}

	/// Calls apply(State&) if a preset is waiting, then retires it. Returns whether one was applied.
	template <typename Apply>
	bool applyPending(Apply&& apply) {
		State* preset = pending_.exchange(nullptr, std::memory_order_acq_rel);
		if (preset == nullptr) {
			return false;
		}
		std::forward<Apply>(apply)(*preset);
		State* head = retired_.load(std::memory_order_relaxed);
		do {
			preset->nextRetired = head;
		} while (!retired_.compare_exchange_weak(head, preset, std::memory_order_release, std::memory_order_relaxed));
		return true;
	}

	/// Destroys every preset the audio thread has finished with.
	void reclaim() {
		State* list = retired_.exchange(nullptr, std::memory_order_acquire);
		while (list != nullptr) {
			std::unique_ptr<State> preset(list);
			list = std::exchange(preset->nextRetired, nullptr);
		}
	}

	/// Destroys the waiting preset without applying it, along with every retired one.
	void clear() {
		std::unique_ptr<State> dropped(pending_.exchange(nullptr, std::memory_order_acq_rel));
		reclaim();
	}

	[[nodiscard]] bool hasPending() const noexcept { return pending_.load(std::memory_order_acquire) != nullptr; }
	[[nodiscard]] bool hasRetired() const noexcept { return retired_.load(std::memory_order_acquire) != nullptr; }

private:
	std::atomic<State*> pending_{nullptr};
	std::atomic<State*> retired_{nullptr};
};

} // namespace deluge::vst
