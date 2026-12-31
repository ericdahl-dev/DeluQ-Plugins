#include <catch2/catch_test_macros.hpp>

#include "common/preset_handoff.h"
#include "host_shim/memory_shim.h"
#include <atomic>
#include <memory>
#include <thread>

using namespace deluge::vst;

namespace {

struct FakePreset {
	FakePreset(int idIn, std::atomic<int>& aliveIn) : id(idIn), alive(aliveIn) { ++alive; }
	~FakePreset() { --alive; }
	int id;
	std::atomic<int>& alive;
	FakePreset* nextRetired{nullptr};
};

using Handoff = PresetHandoff<FakePreset>;

} // namespace

TEST_CASE("PresetHandoff: applies the newest preset once and destroys it only on reclaim", "[preset_handoff]") {
	std::atomic<int> alive{0};
	Handoff handoff;
	int applied = 0;
	const auto apply = [&](FakePreset& p) { applied = p.id; };

	REQUIRE_FALSE(handoff.applyPending(apply));

	handoff.publish(std::make_unique<FakePreset>(1, alive));
	handoff.publish(std::make_unique<FakePreset>(2, alive));
	REQUIRE(alive == 1); // the replaced preset is gone
	REQUIRE(handoff.hasPending());

	REQUIRE(handoff.applyPending(apply));
	REQUIRE(applied == 2);
	REQUIRE_FALSE(handoff.hasPending());
	REQUIRE(handoff.hasRetired());
	REQUIRE(alive == 1);
	REQUIRE_FALSE(handoff.applyPending(apply));

	handoff.publish(std::make_unique<FakePreset>(3, alive));
	REQUIRE(handoff.applyPending(apply));
	REQUIRE(alive == 2);
	handoff.reclaim();
	REQUIRE(alive == 0);
	REQUIRE_FALSE(handoff.hasRetired());
}

// The processors stop polling, and saves trust the knobs, once nothing is pending. A preset that is being applied counts.
TEST_CASE("PresetHandoff: a preset is pending until it has been applied", "[preset_handoff]") {
	std::atomic<int> alive{0};
	Handoff handoff;
	handoff.publish(std::make_unique<FakePreset>(1, alive));
	bool pendingMeanwhile = false;
	REQUIRE(handoff.applyPending([&](FakePreset&) { pendingMeanwhile = handoff.hasPending(); }));
	CHECK(pendingMeanwhile);
	CHECK_FALSE(handoff.hasPending());
}

TEST_CASE("PresetHandoff: destruction frees waiting and retired presets", "[preset_handoff]") {
	std::atomic<int> alive{0};
	{
		Handoff handoff;
		handoff.publish(std::make_unique<FakePreset>(1, alive));
		handoff.applyPending([](FakePreset&) {});
		handoff.publish(std::make_unique<FakePreset>(2, alive));
		REQUIRE(alive == 2);
	}
	REQUIRE(alive == 0);
}

TEST_CASE("PresetHandoff: applying never allocates or frees", "[preset_handoff][rt_safety]") {
	std::atomic<int> alive{0};
	Handoff handoff;
	handoff.publish(std::make_unique<FakePreset>(1, alive));
	resetRtAllocViolationCounts();
	{
		RtAllocGuard guard;
		handoff.applyPending([](FakePreset&) {});
	}
	REQUIRE(getRtAllocViolationCount() == 0);
	REQUIRE(getRtDeallocViolationCount() == 0);
}

TEST_CASE("PresetHandoff: concurrent publish, apply and reclaim lose and leak nothing", "[preset_handoff]") {
	constexpr int kPresets = 20000;
	std::atomic<int> alive{0};
	std::atomic<bool> done{false};
	int last = 0;
	bool inOrder = true;
	{
		Handoff handoff;
		const auto apply = [&](FakePreset& p) {
			inOrder = inOrder && p.id > last;
			last = p.id;
		};
		std::thread audio([&] {
			while (!done.load(std::memory_order_acquire)) {
				handoff.applyPending(apply);
			}
			handoff.applyPending(apply);
		});
		for (int i = 1; i <= kPresets; ++i) {
			handoff.publish(std::make_unique<FakePreset>(i, alive));
			handoff.reclaim();
		}
		done.store(true, std::memory_order_release);
		audio.join();
	}
	REQUIRE(inOrder);
	REQUIRE(last == kPresets);
	REQUIRE(alive == 0);
}
