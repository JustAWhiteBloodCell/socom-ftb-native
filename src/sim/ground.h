#pragma once

#include <array>
#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <span>
#include <utility>
#include <vector>

#include "formats/collision.h"
#include "sim/rules.h"

namespace socom::sim {

using Vector = std::array<float, 3>;

// What things stand on and run into. Not part of a state: it is as the level has it, without what a state says is gone. docs/re/gameplay-collision.md
class Ground {
public:
	explicit Ground(std::span<const formats::CollisionPolygon> polygons);

	// Leaves out what is of these nodes from now on, and nothing else.
	void without(const std::set<std::uint32_t> &nodes);

	// Whether anything is of this node, there or not.
	[[nodiscard]] bool has(std::uint32_t node) const { return ofNode_.contains(node); }

	// Nodes that are turned about an axis through a place, a right-handed angle; all others are as the level has them.
	struct Turn {
		std::uint32_t node = 0;
		Vector at{}, up{};
		float angle = 0;
		Vector shift{};  // then
		bool operator==(const Turn &) const = default;
	};
	void turn(const std::vector<Turn> &turns);
	[[nodiscard]] static Vector turned(const Turn &turn, const Vector &point);

	// Where a body rests: a sphere whose lowest point is the feet.
	struct Support {
		float feet = 0;
		Vector normal{};    // of what it touches
		bool face = false;  // touches a face, not an edge or a corner
		std::uint8_t ambience = 0;  // of what it rests on
	};
	// The highest place at x and z with feet no higher than that. Water is looked through, if there is anything below.
	[[nodiscard]] std::optional<Support> support(float x, float z, float highest) const;
	// Where someone stands at x and z, no higher than highest: on the face right under that point, as the game's teammate does
	// (re/gameplay-ai.md, "On edges, steps and walls"), not on an edge that the sphere of the body would rest on beside a desk or a log.
	// Where no face is under it, as support.
	[[nodiscard]] std::optional<Support> stand(float x, float z, float highest) const;

	// Whether any face is under x and z no higher than highest, however steep: the game puts the player back where they began only over
	// nothing at all, and slides them down a face too steep to hold (re/gameplay-collision.md, "Rules").
	[[nodiscard]] bool under(float x, float z, float highest) const;
	// The highest face right under x and z no higher than highest, however steep, with the height of its plane there as the feet.
	// Not water, nor what is walked through.
	[[nodiscard]] std::optional<Support> face(float x, float z, float highest) const;

	// The lowest water over a point of the ground.
	[[nodiscard]] std::optional<float> water(float x, float z, float lowest) const;

	// How far to move a body along x and z so that it is clear of walls. Two of them may take several calls.
	// A face the body was behind at from does not push it: it went through from the back (gameplay-collision.md, "From behind").
	[[nodiscard]] std::array<float, 2> clear(const Vector &feet, float radius = rules::kWall, const std::optional<Vector> &from = std::nullopt) const;

	// How far the body goes from feet along way, level and of length 1, up to length, until a wall comes within radius of it, and
	// how squarely that wall meets the way. Walls already within reach of at are left out: they are what it slides along.
	struct Reach {
		float along = 0;
		float across = 0;
	};
	[[nodiscard]] std::optional<Reach> reach(const Vector &feet, const std::array<float, 2> &way, float length, float radius, const Vector &at) const;

	// The part of the way from one point to another, 0 to 1, that nothing is in that stops a shot.
	[[nodiscard]] float open(const Vector &from, const Vector &to) const;

	// The first thing in the way, water too.
	struct Struck {
		float part = 0;
		std::uint32_t material = 0;
		Vector normal{};  // towards where it came from
		std::uint32_t node = 0;  // what it is of, of those apart
	};
	[[nodiscard]] std::optional<Struck> struck(const Vector &from, const Vector &to) const;
	// The first thing in the way that a body meets: not water, nor what is walked through, nor a face from behind.
	[[nodiscard]] std::optional<Struck> met(const Vector &from, const Vector &to) const;

	std::size_t triangles() const { return triangles_.size(); }

private:
	struct Triangle {
		std::array<Vector, 3> corners;
		Vector normal;  // to its front; nothing is stopped by its back
		std::uint32_t material;
		std::uint32_t below = 0;
		bool gone = false;
		std::uint8_t ambience = 0;
		bool walkedThrough = false;
	};
	using Cell = std::pair<std::int32_t, std::int32_t>;

	// Calls f with every triangle that can be within the rectangle, some more than once, in a fixed order.
	template <typename F>
	void near(float lowX, float lowZ, float highX, float highZ, F &&f) const;

	// Calls f with what is in the way, and where, and from then on only with what is before all for which it said true.
	template <typename F>
	void crossed(const Vector &from, const Vector &to, F &&f) const;

	std::vector<Triangle> triangles_;
	std::map<Cell, std::vector<std::uint32_t>> cells_;
	// Puts a triangle where it is found, or takes it away from there.
	void file(std::uint32_t index, bool away);

	std::map<std::uint32_t, std::vector<std::uint32_t>> ofNode_;
	std::map<std::uint32_t, Triangle> straight_;  // those that were turned, as they were
	std::vector<Turn> turns_;
	std::set<std::uint32_t> gone_;
	std::vector<std::uint32_t> large_;  // those over too many cells
};

}  // namespace socom::sim
