#pragma once

#include <array>
#include <cstdint>
#include <map>
#include <optional>
#include <span>
#include <utility>
#include <vector>

#include "formats/collision.h"

namespace socom::sim {

using Vector = std::array<float, 3>;

// What things stand on and run into. Does not change, so it is not part of a state. docs/re/gameplay-collision.md
class Ground {
public:
	explicit Ground(std::span<const formats::CollisionPolygon> polygons);

	// Where a body rests: a sphere whose lowest point is the feet.
	struct Support {
		float feet = 0;
		Vector normal{};    // of what it touches
		bool face = false;  // touches a face, not an edge or a corner
	};
	// The highest place at x and z with feet no higher than that. Water is looked through, if there is anything below.
	enum class Over : std::uint8_t { Everything, NothingSteep };  // the other: but for faces too steep to stand on
	[[nodiscard]] std::optional<Support> support(float x, float z, float highest, Over over = Over::Everything) const;

	// The lowest water over a point of the ground.
	[[nodiscard]] std::optional<float> water(float x, float z, float lowest) const;

	// How far to move a sphere along x and z so that it is clear of everything. Two walls may take several calls.
	[[nodiscard]] std::array<float, 2> clear(const Vector &center, float radius) const;

	// The part of the way from one point to another, 0 to 1, that nothing is in.
	[[nodiscard]] float open(const Vector &from, const Vector &to) const;

	std::size_t triangles() const { return triangles_.size(); }

private:
	struct Triangle {
		std::array<Vector, 3> corners;
		Vector normal;  // up, if it is not upright
		std::uint32_t material;
	};
	using Cell = std::pair<std::int32_t, std::int32_t>;

	// Calls f with every triangle that can be within the rectangle, some more than once, in a fixed order.
	template <typename F>
	void near(float lowX, float lowZ, float highX, float highZ, F &&f) const;

	std::vector<Triangle> triangles_;
	std::map<Cell, std::vector<std::uint32_t>> cells_;
	std::vector<std::uint32_t> large_;  // those over too many cells
};

}  // namespace socom::sim
