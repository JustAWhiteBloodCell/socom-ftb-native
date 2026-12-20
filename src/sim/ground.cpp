#include "sim/ground.h"

#include <algorithm>
#include <cmath>

#include "sim/rules.h"

namespace socom::sim {

namespace {

constexpr float kCell = 32;
constexpr std::size_t kMostCells = 1024;  // of a triangle
constexpr float kUpright = 1e-3f;         // a face whose normal is less up than this holds nothing
constexpr float kFarthest = 2e6f;
constexpr float kSame = 1e-3f;            // heights closer than this are the same

Vector sub(const Vector &a, const Vector &b) { return {a[0] - b[0], a[1] - b[1], a[2] - b[2]}; }
float dot(const Vector &a, const Vector &b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
Vector cross(const Vector &a, const Vector &b) { return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]}; }
Vector along(const Vector &a, const Vector &d, float t) { return {a[0] + d[0] * t, a[1] + d[1] * t, a[2] + d[2] * t}; }

// Whether a point is inside a triangle, seen from above.
bool insideFromAbove(const std::array<Vector, 3> &c, float x, float z) {
	bool positive = false, negative = false;
	for (std::size_t i = 0; i < 3; ++i) {
		const Vector &a = c[i], &b = c[(i + 1) % 3];
		const float side = (b[0] - a[0]) * (z - a[2]) - (b[2] - a[2]) * (x - a[0]);
		positive = positive || side > 0;
		negative = negative || side < 0;
	}
	return !(positive && negative);
}

Vector closestOnSegment(const Vector &a, const Vector &b, const Vector &p) {
	const Vector d = sub(b, a);
	const float length = dot(d, d);
	return along(a, d, length > 0 ? std::clamp(dot(sub(p, a), d) / length, 0.0f, 1.0f) : 0.0f);
}

Vector closestOnTriangle(const std::array<Vector, 3> &c, const Vector &normal, const Vector &p) {
	// Inside the prism over the triangle the closest point is on the face.
	bool inside = true;
	for (std::size_t i = 0; i < 3; ++i) {
		inside = inside && dot(cross(normal, sub(c[(i + 1) % 3], c[i])), sub(p, c[i])) * dot(cross(normal, sub(c[(i + 1) % 3], c[i])), sub(c[(i + 2) % 3], c[i])) >= 0;
	}
	if (inside) {
		return along(p, normal, -dot(normal, sub(p, c[0])));
	}
	Vector best = closestOnSegment(c[0], c[1], p);
	for (std::size_t i = 1; i < 3; ++i) {
		const Vector other = closestOnSegment(c[i], c[(i + 1) % 3], p);
		const Vector a = sub(p, best), b = sub(p, other);
		if (dot(b, b) < dot(a, a)) {
			best = other;
		}
	}
	return best;
}

}  // namespace

Ground::Ground(std::span<const formats::CollisionPolygon> polygons) {
	for (const formats::CollisionPolygon &polygon : polygons) {
		// Some are not flat, so each is taken as triangles.
		for (std::size_t i = 2; i < polygon.corners.size(); ++i) {
			Triangle triangle{{polygon.corners[0], polygon.corners[i - 1], polygon.corners[i]}, {}, polygon.material, polygon.below, false, polygon.ambience, polygon.walkedThrough};
			const auto &c = triangle.corners;
			triangle.normal = cross(sub(c[1], c[0]), sub(c[2], c[0]));
			const float length = std::sqrt(dot(triangle.normal, triangle.normal));
			if (!std::isnormal(length)) {
				continue;  // without area
			}
			for (float &value : triangle.normal) {
				value /= length;
			}
			const auto index = static_cast<std::uint32_t>(triangles_.size());
			triangles_.push_back(triangle);
			if (triangle.below != 0) {
				ofNode_[triangle.below].push_back(index);
			}
			file(index, false);
		}
	}
}

void Ground::file(std::uint32_t index, bool away) {
	// In the order of the triangles, whenever they come.
	const auto change = [&](std::vector<std::uint32_t> &list) {
		const auto at = std::ranges::lower_bound(list, index);
		if (!away) {
			list.insert(at, index);
		} else if (at != list.end() && *at == index) {
			list.erase(at);
		}
	};
	const auto &c = triangles_[index].corners;
	const auto cell = [](float value) { return static_cast<std::int32_t>(std::floor(value / kCell)); };
	const auto [lowX, highX] = std::minmax({c[0][0], c[1][0], c[2][0]});
	const auto [lowZ, highZ] = std::minmax({c[0][2], c[1][2], c[2][2]});
	const auto wide = static_cast<std::size_t>(cell(highX) - cell(lowX) + 1), deep = static_cast<std::size_t>(cell(highZ) - cell(lowZ) + 1);
	if (wide * deep > kMostCells) {
		change(large_);
		return;
	}
	for (std::int32_t x = cell(lowX); x <= cell(highX); ++x) {
		for (std::int32_t z = cell(lowZ); z <= cell(highZ); ++z) {
			change(cells_[{x, z}]);
		}
	}
}

Vector Ground::turned(const Turn &turn, const Vector &point) {
	const Vector p = sub(point, turn.at);
	const float s = std::sin(turn.angle), c = std::cos(turn.angle), d = dot(turn.up, p) * (1 - c);
	const Vector side = cross(turn.up, p);
	const auto along = [&](std::size_t i) { return turn.at[i] + p[i] * c + side[i] * s + turn.up[i] * d + turn.shift[i]; };
	return {along(0), along(1), along(2)};
}

void Ground::turn(const std::vector<Turn> &turns) {
	if (turns == turns_) {
		return;
	}
	const auto put = [&](std::uint32_t index, const Triangle &where) {
		file(index, true);
		triangles_[index].corners = where.corners;
		triangles_[index].normal = where.normal;
		file(index, false);
	};
	for (const auto &[index, as] : straight_) {
		put(index, as);
	}
	straight_.clear();
	turns_ = turns;
	for (const Turn &one : turns) {
		const auto found = ofNode_.find(one.node);
		if (found == ofNode_.end() || !(std::abs(one.angle) < 1e3f)) {
			continue;
		}
		for (const std::uint32_t index : found->second) {
			Triangle there = triangles_[index];
			if (!straight_.emplace(index, there).second) {
				continue;
			}
			for (Vector &corner : there.corners) {
				corner = turned(one, corner);
			}
			Turn axis = one;
			axis.at = axis.shift = {};
			there.normal = turned(axis, there.normal);
			put(index, there);
		}
	}
}

void Ground::without(const std::set<std::uint32_t> &nodes) {
	if (nodes == gone_) {
		return;
	}
	gone_ = nodes;
	for (Triangle &triangle : triangles_) {
		triangle.gone = triangle.below != 0 && nodes.contains(triangle.below);
	}
}

template <typename F>
void Ground::near(float lowX, float lowZ, float highX, float highZ, F &&f) const {
	// Nothing is out there, and such numbers have no cell. This also leaves out what is not a number.
	if (!(lowX > -kFarthest && lowZ > -kFarthest && highX < kFarthest && highZ < kFarthest)) {
		return;
	}
	for (const std::uint32_t index : large_) {
		if (!triangles_[index].gone) {
			f(triangles_[index]);
		}
	}
	const auto cell = [](float value) { return static_cast<std::int32_t>(std::floor(value / kCell)); };
	for (std::int32_t x = cell(lowX); x <= cell(highX); ++x) {
		for (std::int32_t z = cell(lowZ); z <= cell(highZ); ++z) {
			const auto found = cells_.find({x, z});
			for (const std::uint32_t index : found == cells_.end() ? std::span<const std::uint32_t>{} : std::span(found->second)) {
				if (!triangles_[index].gone) {
					f(triangles_[index]);
				}
			}
		}
	}
}

std::optional<Ground::Support> Ground::support(float x, float z, float highest) const {
	constexpr float r = rules::kBody;
	std::optional<Support> best, water, ridge;
	near(x - r, z - r, x + r, z + r, [&](const Triangle &triangle) {
		if (triangle.normal[1] < rules::kHolds) {
			return;
		}
		const bool wet = triangle.material == rules::kWater, steep = triangle.normal[1] < rules::kGround;
		const float sink = triangle.material == rules::kSoft ? rules::kSink : 0;
		// The sphere's middle is at height y when it touches a point of the triangle.
		const auto touch = [&](float y, const Vector &point, bool face) {
			auto &found = wet ? water : steep && !face ? ridge : best;
			const float feet = y - r - sink;
			if (feet > highest || (found && (feet < found->feet - kSame || (feet < found->feet + kSame && (found->face || !face))))) {
				return;
			}
			found = Support{feet, {(x - point[0]) / r, (y - point[1]) / r, (z - point[2]) / r}, face, triangle.ambience};
		};
		const auto &c = triangle.corners;
		const Vector &n = triangle.normal;
		const float px = x - r * n[0], pz = z - r * n[2];
		if (insideFromAbove(c, px, pz)) {
			const float py = c[0][1] - (n[0] * (px - c[0][0]) + n[2] * (pz - c[0][2])) / n[1];
			touch(py + r * n[1], {px, py, pz}, true);
		}
		for (std::size_t i = 0; i < 3; ++i) {
			// On an edge the sphere is as high as the highest point over it that it can have: where the
			// way up along the edge and the way down around the sphere are equally steep.
			const Vector &a = c[i], d = sub(c[(i + 1) % 3], a);
			const float flat = d[0] * d[0] + d[2] * d[2];
			const float toX = x - a[0], toZ = z - a[2];
			float t = 0;
			if (flat > 0) {
				const float middle = (toX * d[0] + toZ * d[2]) / flat;
				const float aside = toX * toX + toZ * toZ - middle * middle * flat;
				if (aside >= r * r) {
					continue;
				}
				const float off = std::sqrt((r * r - aside) / (flat * (flat + d[1] * d[1]))) * d[1];
				t = std::clamp(middle + off, 0.0f, 1.0f);
			}
			// This has the corners too. An upright edge has only its start here; its end is the next one's.
			const Vector point = along(a, d, t);
			const float away = (x - point[0]) * (x - point[0]) + (z - point[2]) * (z - point[2]);
			if (away < r * r) {
				touch(point[1] + std::sqrt(r * r - away), point, false);
			}
		}
	});
	// An edge of faces too steep to stand on holds only where nothing that can be stood on is within a step below it, as on the seam
	// of a steep ridge (gameplay-collision.md, "Rules").
	if (ridge && (!best || best->feet < ridge->feet - rules::kClimb)) {
		return ridge;
	}
	return best ? best : water;
}

std::optional<Ground::Support> Ground::stand(float x, float z, float highest) const {
	std::optional<Support> best, water;
	near(x, z, x, z, [&](const Triangle &triangle) {
		const auto &c = triangle.corners;
		const Vector &n = triangle.normal;
		if (n[1] < rules::kHolds || !insideFromAbove(c, x, z)) {
			return;
		}
		auto &found = triangle.material == rules::kWater ? water : best;
		const float sink = triangle.material == rules::kSoft ? rules::kSink : 0;
		const float feet = c[0][1] - (n[0] * (x - c[0][0]) + n[2] * (z - c[0][2])) / n[1] - sink;
		if (feet <= highest && (!found || feet > found->feet)) {
			found = Support{feet, n, true, triangle.ambience};
		}
	});
	// Where no face is under the point, as on the seam of a ridge or at a gap of the level's own, the body's sphere rests on what is near.
	return best ? best : water ? water : support(x, z, highest);
}

bool Ground::under(float x, float z, float highest) const {
	bool found = false;
	near(x, z, x, z, [&](const Triangle &triangle) {
		const auto &c = triangle.corners;
		const Vector &n = triangle.normal;
		if (found || n[1] <= kUpright || !insideFromAbove(c, x, z)) {
			return;
		}
		found = c[0][1] - (n[0] * (x - c[0][0]) + n[2] * (z - c[0][2])) / n[1] <= highest;
	});
	return found;
}

std::optional<Ground::Support> Ground::face(float x, float z, float highest) const {
	std::optional<Support> best;
	near(x, z, x, z, [&](const Triangle &triangle) {
		const auto &c = triangle.corners;
		const Vector &n = triangle.normal;
		if (triangle.material == rules::kWater || triangle.walkedThrough || n[1] <= kUpright || !insideFromAbove(c, x, z)) {
			return;
		}
		const float y = c[0][1] - (n[0] * (x - c[0][0]) + n[2] * (z - c[0][2])) / n[1];
		if (y <= highest && (!best || y > best->feet)) {
			best = Support{y, n, true, triangle.ambience};
		}
	});
	return best;
}

std::optional<float> Ground::water(float x, float z, float lowest) const {
	std::optional<float> best;
	near(x, z, x, z, [&](const Triangle &triangle) {
		const auto &c = triangle.corners;
		const Vector &n = triangle.normal;
		if (triangle.material != rules::kWater || n[1] <= kUpright || !insideFromAbove(c, x, z)) {
			return;
		}
		const float y = c[0][1] - (n[0] * (x - c[0][0]) + n[2] * (z - c[0][2])) / n[1];
		if (y > lowest && (!best || y < *best)) {
			best = y;
		}
	});
	return best;
}

std::array<float, 2> Ground::clear(const Vector &feet, float radius, const std::optional<Vector> &from) const {
	std::array<float, 2> move{};
	float most = 1e-4f;  // Of the triangles, the one that asks for the farthest move.
	near(feet[0] - radius, feet[2] - radius, feet[0] + radius, feet[2] + radius, [&](const Triangle &triangle) {
		const Vector &n = triangle.normal;
		if (triangle.material == rules::kWater || triangle.walkedThrough || n[1] < rules::kCeiling) {
			return;
		}
		for (const float height : rules::kWallHeights) {
			const Vector center{feet[0], feet[1] + height, feet[2]};
			const Vector point = closestOnTriangle(triangle.corners, n, center);
			Vector away = sub(center, point);
			const float off = std::sqrt(dot(away, away));
			if (off >= radius || dot(n, sub(center, triangle.corners[0])) <= 0) {
				continue;
			}
			if (from && dot(n, sub(Vector{(*from)[0], (*from)[1] + height, (*from)[2]}, triangle.corners[0])) <= 0) {
				continue;
			}
			const bool face = dot(away, n) > 0.999f * off;
			const float up = away[1] / radius;
			// The faces that hold are what is walked on. Edges are gone over or under.
			if (face ? n[1] >= rules::kHolds : up > rules::kOver || up < rules::kUnder) {
				continue;
			}
			const float flat = std::sqrt(away[0] * away[0] + away[2] * away[2]);
			// Out of a face until it is as far as the radius, out of an edge at the height that it has.
			const float need = face ? (radius - off) / flat * off : std::sqrt(radius * radius - away[1] * away[1]) - flat;
			if (need > most) {
				most = need;
				move = {away[0] / flat * need, away[2] / flat * need};
			}
		}
	});
	return move;
}

namespace {

constexpr float kTouching = 0.005f;  // ours: what is this near the wall's distance is being slid along

}  // namespace

std::optional<Ground::Reach> Ground::reach(const Vector &feet, const std::array<float, 2> &way, float length, float radius, const Vector &at) const {
	std::optional<Reach> out;
	const Vector d{way[0], 0, way[1]};
	const float lowX = std::min(feet[0], feet[0] + way[0] * length) - radius, highX = std::max(feet[0], feet[0] + way[0] * length) + radius;
	const float lowZ = std::min(feet[2], feet[2] + way[1] * length) - radius, highZ = std::max(feet[2], feet[2] + way[1] * length) + radius;
	near(lowX, lowZ, highX, highZ, [&](const Triangle &triangle) {
		const Vector &n = triangle.normal;
		const float across = -dot(n, d);
		if (triangle.material == rules::kWater || triangle.walkedThrough || n[1] >= rules::kHolds || n[1] < rules::kCeiling || across <= 0) {
			return;
		}
		for (const float height : rules::kWallHeights) {
			const Vector start{feet[0], feet[1] + height, feet[2]}, now{at[0], at[1] + height, at[2]};
			const auto off = [&](float t) {
				const Vector c{start[0] + d[0] * t, start[1], start[2] + d[2] * t};
				const Vector away = sub(c, closestOnTriangle(triangle.corners, n, c));
				return std::sqrt(dot(away, away));
			};
			// By the plane, so that the other triangles of what is slid along are left out too.
			if (dot(n, sub(start, triangle.corners[0])) <= 0 || dot(n, sub(now, triangle.corners[0])) <= radius + rules::kSkin + kTouching) {
				continue;
			}
			// The distance from a point going straight to a triangle falls, then rises: its least, then where it first is radius.
			float low = 0, high = length;
			for (int i = 0; i < 40; ++i) {
				const float a = low + (high - low) / 3, b = high - (high - low) / 3;
				if (off(a) < off(b)) {
					high = b;
				} else {
					low = a;
				}
			}
			if (off(low) > radius) {
				continue;
			}
			float before = 0, touch = low;
			for (int i = 0; i < 40; ++i) {
				const float mid = (before + touch) / 2;
				if (off(mid) > radius) {
					before = mid;
				} else {
					touch = mid;
				}
			}
			if (!out || touch < out->along) {
				out = Reach{touch, across};
			}
		}
	});
	return out;
}

template <typename F>
void Ground::crossed(const Vector &from, const Vector &to, F &&f) const {
	const Vector way = sub(to, from);
	float part = 1;
	near(std::min(from[0], to[0]), std::min(from[2], to[2]), std::max(from[0], to[0]), std::max(from[2], to[2]), [&](const Triangle &triangle) {
		const float slope = dot(triangle.normal, way);
		if (std::abs(slope) < 1e-6f) {
			return;
		}
		const float t = dot(triangle.normal, sub(triangle.corners[0], from)) / slope;
		if (t < 0 || t >= part) {
			return;
		}
		const Vector point = along(from, way, t);
		for (std::size_t i = 0; i < 3; ++i) {
			const Vector edge = sub(triangle.corners[(i + 1) % 3], triangle.corners[i]);
			if (dot(cross(triangle.normal, edge), sub(point, triangle.corners[i])) * dot(cross(triangle.normal, edge), sub(triangle.corners[(i + 2) % 3], triangle.corners[i])) < 0) {
				return;
			}
		}
		if (f(triangle, t)) {
			part = t;
		}
	});
}

namespace {

// What only stops who walks.
bool lets(std::uint32_t material) { return material >= rules::kFirstThrough && material <= rules::kLastThrough; }

}  // namespace

float Ground::open(const Vector &from, const Vector &to) const {
	float part = 1;
	crossed(from, to, [&](const Triangle &triangle, float t) {
		if (triangle.material == rules::kWater || lets(triangle.material)) {
			return false;
		}
		part = t;
		return true;
	});
	return part;
}

std::optional<Ground::Struck> Ground::struck(const Vector &from, const Vector &to) const {
	std::optional<Struck> out;
	const Vector way = sub(to, from);
	crossed(from, to, [&](const Triangle &triangle, float t) {
		if (lets(triangle.material)) {
			return false;
		}
		const float side = dot(triangle.normal, way) > 0 ? -1.0f : 1.0f;
		out = Struck{t, triangle.material, {triangle.normal[0] * side, triangle.normal[1] * side, triangle.normal[2] * side}, triangle.below};
		return true;
	});
	return out;
}

std::optional<Ground::Struck> Ground::met(const Vector &from, const Vector &to) const {
	std::optional<Struck> out;
	const Vector way = sub(to, from);
	crossed(from, to, [&](const Triangle &triangle, float t) {
		// From behind, a face lets anyone through (gameplay-collision.md, "From behind").
		if (triangle.material == rules::kWater || triangle.walkedThrough || dot(triangle.normal, way) >= 0) {
			return false;
		}
		out = Struck{t, triangle.material, triangle.normal, triangle.below};
		return true;
	});
	return out;
}

}  // namespace socom::sim
