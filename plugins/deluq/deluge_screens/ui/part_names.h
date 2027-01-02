#pragma once

#include <cstdint>
#include <type_traits>

// The screens' parts include nothing of an engine, so what an engine counts has names of their own here. An engine's enum is taken for one
// of these, and given back, where the compiler sees that it counts the same.
namespace deluge::vst::ui {

namespace names {
enum Source : uint8_t {
	LFO_GLOBAL_1,
	LFO_GLOBAL_2,
	SIDECHAIN,
	ENVELOPE_0,
	ENVELOPE_1,
	ENVELOPE_2,
	ENVELOPE_3,
	LFO_LOCAL_1,
	LFO_LOCAL_2,
	X,
	Y,
	AFTERTOUCH,
	VELOCITY,
	NOTE,
	RANDOM,
	NONE,
	SOON = 254,
	NOT_AVAILABLE = 255,
};
enum class Mode { TRANSISTOR_12DB, TRANSISTOR_24DB, TRANSISTOR_24DB_DRIVE, SVF_BAND, SVF_NOTCH, HPLADDER, OFF, LPG };
enum class Route { HIGH_TO_LOW, LOW_TO_HIGH, PARALLEL };

template <typename E>
concept Sources = std::is_enum_v<E> && !std::is_same_v<E, Source> && requires {
	requires int(E::LFO_GLOBAL_1) == LFO_GLOBAL_1 && int(E::SIDECHAIN) == SIDECHAIN && int(E::ENVELOPE_0) == ENVELOPE_0;
	requires int(E::LFO_LOCAL_1) == LFO_LOCAL_1 && int(E::X) == X && int(E::AFTERTOUCH) == AFTERTOUCH && int(E::VELOCITY) == VELOCITY;
	requires int(E::RANDOM) == RANDOM && int(E::NONE) == NONE && int(E::SOON) == SOON && int(E::NOT_AVAILABLE) == NOT_AVAILABLE;
};
template <typename E>
concept Modes = std::is_enum_v<E> && !std::is_same_v<E, Mode> && requires {
	requires int(E::TRANSISTOR_12DB) == int(Mode::TRANSISTOR_12DB) && int(E::TRANSISTOR_24DB_DRIVE) == int(Mode::TRANSISTOR_24DB_DRIVE);
	requires int(E::SVF_BAND) == int(Mode::SVF_BAND) && int(E::HPLADDER) == int(Mode::HPLADDER) && int(E::OFF) == int(Mode::OFF);
};
template <typename E>
concept Routes = std::is_enum_v<E> && !std::is_same_v<E, Route> && requires {
	requires int(E::HIGH_TO_LOW) == int(Route::HIGH_TO_LOW) && int(E::PARALLEL) == int(Route::PARALLEL);
};
} // namespace names

/// A modulation source
struct ModSource {
	static constexpr int kCount = names::NONE;
	names::Source value = names::NONE;

	constexpr ModSource(names::Source own = names::NONE) : value(own) {}
	template <names::Sources E>
	constexpr ModSource(E source) : value(names::Source(source)) {}
	template <names::Sources E>
	constexpr operator E() const {
		return E(value);
	}
	constexpr bool operator==(ModSource const&) const = default;
};

/// What a filter does, for its curve
struct CurveMode {
	using enum names::Mode;
	names::Mode value = OFF;

	constexpr CurveMode(names::Mode own = OFF) : value(own) {}
	template <names::Modes E>
	constexpr CurveMode(E mode) : value(names::Mode(mode)) {}
	constexpr bool operator==(CurveMode const&) const = default;
};
struct CurveRoute {
	using enum names::Route;
	names::Route value = HIGH_TO_LOW;

	constexpr CurveRoute(names::Route own = HIGH_TO_LOW) : value(own) {}
	template <names::Routes E>
	constexpr CurveRoute(E route) : value(names::Route(route)) {}
	constexpr bool operator==(CurveRoute const&) const = default;
};

} // namespace deluge::vst::ui
