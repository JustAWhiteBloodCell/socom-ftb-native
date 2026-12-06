#pragma once

#include <array>
#include <expected>
#include <optional>
#include <span>
#include <vector>

#include "disc/disc.h"

namespace socom::formats {

// What something does as time goes: a camera, a part of a body, a thing of a level. docs/re/scenes.md
struct Motion {
	using Vector = std::array<float, 3>;
	using Quaternion = std::array<float, 4>;  // x, y, z, w
	// Powers of the time since the key begins, by component.
	using Curve = std::array<std::array<float, 4>, 3>;
	struct Place {
		float begin = 0, end = 0;
		Curve curve{};
	};
	struct Turn {
		float begin = 0, end = 0;
		Quaternion from{0, 0, 0, 1};
		Curve curve{};  // of half the angle times the axis, before what it turns from
	};
	std::vector<Place> places;  // in the order of time
	std::vector<Turn> turns;

	[[nodiscard]] float length() const;
	// At a time; before the first key as at its beginning, and after the last as at its end. Nothing if there are no such keys.
	[[nodiscard]] std::optional<Vector> placeAt(float time) const;
	[[nodiscard]] std::optional<Quaternion> turnAt(float time) const;
};

// Those of a ZANM entry, in their order. Entries may have none.
[[nodiscard]] std::expected<std::vector<Motion>, disc::Error> parseMotions(std::span<const std::byte> entry);

// Where the words of a ZANM's header that FTB2's layout has begin: after word 4, which is 14 and 4 for each word more
// there is (docs/re/ftb1.md, the front end). Nothing if word 4 is not so, or the header does not fit.
[[nodiscard]] std::optional<std::size_t> headerShift(std::span<const std::byte> entry);

}  // namespace socom::formats
