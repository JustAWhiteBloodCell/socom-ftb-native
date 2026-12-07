#include "sim/ai_way.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <queue>
#include <tuple>

#include "sim/combat.h"
#include "sim/rules.h"

namespace socom::sim {

namespace {

using Map = formats::AiGrid::Map;
constexpr float kCell = formats::AiGrid::kCell;

struct Cell {
	std::int32_t x = 0, z = 0;
	bool operator==(const Cell &) const = default;
};

std::optional<Cell> cellOf(const Map &map, const Vector &at) {
	const float x = (at[0] - map.low[0]) / kCell, z = (at[2] - map.low[2]) / kCell;
	if (!(x >= 0 && z >= 0) || x >= static_cast<float>(map.width) || z >= static_cast<float>(map.depth) || at[1] < map.low[1] - rules::kMapEdge || at[1] > map.high[1] + rules::kMapEdge) {
		return std::nullopt;
	}
	return Cell{static_cast<std::int32_t>(x), static_cast<std::int32_t>(z)};
}

// The kinds of cell nobody walks: a way does not go over one (re/gameplay-ai.md, "Finding the way").
constexpr std::array<std::uint8_t, 4> kUnwalked{0, 8, 9, 10};

bool walked(const Map &map, const Cell &cell) { return !std::ranges::contains(kUnwalked, map.kindAt(cell.x, cell.z)); }

// A cell a way goes over: of a kind that is walked, with a clearance of 1 or more.
bool isFree(const Map &map, const Cell &cell) {
	const std::uint8_t clear = map.at(cell.x, cell.z);
	return clear != formats::AiGrid::kBlocked && clear >= 1 && walked(map, cell);
}

// The cell itself, or the nearest one around that is free: somebody can stand where nobody goes.
// Nor one behind a wall.
std::optional<Cell> nearest(const Map &map, const Ground &ground, const Vector &at, const Cell &cell) {
	const auto middle = [&](const Cell &c) {
		return Vector{map.low[0] + (static_cast<float>(c.x) + 0.5f) * kCell, at[1] + rules::kTheirMuzzle, map.low[2] + (static_cast<float>(c.z) + 0.5f) * kCell};
	};
	const Vector from{at[0], at[1] + rules::kTheirMuzzle, at[2]};
	for (std::int32_t ring = 0; ring <= rules::kOffWay; ++ring) {
		std::optional<Cell> best;
		for (std::int32_t dz = -ring; dz <= ring; ++dz) {
			for (std::int32_t dx = -ring; dx <= ring; ++dx) {
				const Cell one{cell.x + dx, cell.z + dz};
				const auto far = [&](const Cell &c) { return (c.x - cell.x) * (c.x - cell.x) + (c.z - cell.z) * (c.z - cell.z); };
				if (std::max(std::abs(dx), std::abs(dz)) == ring && isFree(map, one) && (!best || far(one) < far(*best)) && (ring == 0 || ground.open(from, middle(one)) >= 1)) {
					best = one;
				}
			}
		}
		if (best) {
			return best;
		}
	}
	return std::nullopt;
}

// Whether one can go straight from the middle of a cell to that of another.
bool straight(const Map &map, const Cell &a, const Cell &b) {
	const std::int32_t steps = 4 * std::max(std::abs(b.x - a.x), std::abs(b.z - a.z));
	Cell last = a;
	for (std::int32_t i = 1; i <= steps; ++i) {
		const float part = static_cast<float>(i) / static_cast<float>(steps);
		const Cell now{a.x + static_cast<std::int32_t>(std::lround(static_cast<float>(b.x - a.x) * part)), a.z + static_cast<std::int32_t>(std::lround(static_cast<float>(b.z - a.z) * part))};
		if (!isFree(map, now) || (now.x != last.x && now.z != last.z && (!isFree(map, {now.x, last.z}) || !isFree(map, {last.x, now.z})))) {
			return false;
		}
		last = now;
	}
	return true;
}

struct Seen {
	float cost = 0;
	std::uint32_t from = 0;
};

std::optional<std::vector<Cell>> shortest(const Map &map, const Cell &from, const Cell &to) {
	const auto key = [&](const Cell &c) { return static_cast<std::uint32_t>(c.z) * map.width + static_cast<std::uint32_t>(c.x); };
	const auto left = [&](const Cell &c) {
		const auto dx = static_cast<float>(std::abs(c.x - to.x)), dz = static_cast<float>(std::abs(c.z - to.z));
		return std::max(dx, dz) + 0.41421356f * std::min(dx, dz);
	};
	// What costs the same is told apart by the cell.
	std::map<std::uint32_t, Seen> seen;
	using Open = std::tuple<float, std::uint32_t, float>;  // the whole way at least, the cell, the way up to there
	std::priority_queue<Open, std::vector<Open>, std::greater<>> open;
	seen[key(from)] = {0, key(from)};
	open.emplace(left(from), key(from), 0.0f);
	std::size_t looked = 0;
	while (!open.empty() && ++looked <= rules::kMostLooked) {
		const auto [whole, number, cost] = open.top();
		open.pop();
		if (cost > seen[number].cost) {
			continue;
		}
		const Cell cell{static_cast<std::int32_t>(number % map.width), static_cast<std::int32_t>(number / map.width)};
		if (cell == to) {
			std::vector<Cell> way{to};
			for (std::uint32_t at = number; at != key(from);) {
				at = seen[at].from;
				way.push_back({static_cast<std::int32_t>(at % map.width), static_cast<std::int32_t>(at / map.width)});
			}
			std::ranges::reverse(way);
			return way;
		}
		for (std::int32_t dz = -1; dz <= 1; ++dz) {
			for (std::int32_t dx = -1; dx <= 1; ++dx) {
				const Cell next{cell.x + dx, cell.z + dz};
				if ((dx == 0 && dz == 0) || !isFree(map, next)) {
					continue;
				}
				if (dx != 0 && dz != 0 && (!isFree(map, {cell.x + dx, cell.z}) || !isFree(map, {cell.x, cell.z + dz}))) {
					continue;  // it cuts no corners
				}
				const float then = cost + (dx != 0 && dz != 0 ? 1.41421356f : 1.0f);
				const auto known = seen.find(key(next));
				if (known == seen.end() || then < known->second.cost) {
					seen[key(next)] = {then, number};
					open.emplace(then + left(next), key(next), then);
				}
			}
		}
	}
	return std::nullopt;
}

}  // namespace

std::optional<std::array<float, 2>> wayTo(const formats::AiGrid &grid, const Ground &ground, const Vector &from, const Vector &to) {
	for (const Map &map : grid.maps) {
		const auto inFrom = cellOf(map, from), inTo = cellOf(map, to);
		// The way starts on the cell they stand on where it is of a kind that is walked, whatever its clearance, as the game's does.
		// The game has no way at all from one of a kind nobody walks; ours walks onto such cells beside walls, where the game's may not
		// (O53), so from there it starts at the nearest free cell that no wall is before, as the end does (ours).
		const auto a = !inFrom ? std::nullopt : walked(map, *inFrom) ? inFrom : nearest(map, ground, from, *inFrom);
		const auto b = inTo ? nearest(map, ground, to, *inTo) : std::nullopt;
		const auto way = a && b ? shortest(map, *a, *b) : std::nullopt;
		if (!way) {
			continue;
		}
		// As far along it as one can go straight.
		std::size_t last = 0;
		if (*a == *inFrom) {
			last = std::min<std::size_t>(1, way->size() - 1);
			while (last + 1 < way->size() && straight(map, *a, (*way)[last + 1])) {
				++last;
			}
		}
		const Cell &cell = (*way)[last];
		return std::array{map.low[0] + (static_cast<float>(cell.x) + 0.5f) * kCell, map.low[2] + (static_cast<float>(cell.z) + 0.5f) * kCell};
	}
	return std::nullopt;
}

bool clearOver(const Map &map, const Vector &from, const std::array<float, 2> &to) {
	constexpr float kEach = 2;
	constexpr std::array<std::uint8_t, 5> kInTheWay{0, 10, 11, 13, 14};
	if (from[1] < map.low[1] - rules::kMapEdge || from[1] > map.high[1] + rules::kMapEdge) {
		return false;
	}
	const float x = to[0] - from[0], z = to[1] - from[2];
	const int steps = static_cast<int>(std::min(std::hypot(x, z), 100'000.0f) / kEach) + 1;
	for (int i = 0; i <= steps; ++i) {
		const float part = static_cast<float>(i) / static_cast<float>(steps);
		const auto cell = [](float at) { return static_cast<std::int64_t>(std::floor(std::clamp(at / kCell, -1.0f, 1e6f))); };
		if (std::ranges::contains(kInTheWay, map.kindAt(cell(from[0] + part * x - map.low[0]), cell(from[2] + part * z - map.low[2])))) {
			return false;
		}
	}
	return true;
}

std::optional<std::array<float, 2>> placeToFight(const formats::AiGrid &grid, const Vector &from, const Vector &foe, std::uint64_t &random) {
	for (const Map &map : grid.maps) {
		const auto here = cellOf(map, from);
		if (!here || !cellOf(map, foe)) {
			continue;
		}
		for (std::int32_t ring = rules::kFightNearest; ring <= rules::kFightFarthest; ++ring) {
			std::vector<std::array<float, 2>> places;
			for (std::int32_t dz = -ring; dz <= ring; ++dz) {
				for (std::int32_t dx = -ring; dx <= ring; ++dx) {
					const Cell one{here->x + dx, here->z + dz};
					if (std::max(std::abs(dx), std::abs(dz)) != ring || !isFree(map, one)) {
						continue;
					}
					const std::array<float, 2> middle{map.low[0] + (static_cast<float>(one.x) + 0.5f) * kCell, map.low[2] + (static_cast<float>(one.z) + 0.5f) * kCell};
					if (clearOver(map, {middle[0], from[1], middle[1]}, {foe[0], foe[2]})) {
						places.push_back(middle);
					}
				}
			}
			if (places.empty()) {
				continue;
			}
			// Of two the nearer one: they come nearer in the game, and how they choose is not known.
			const auto any = [&] { return places[std::min(static_cast<std::size_t>(chance(random) * static_cast<float>(places.size())), places.size() - 1)]; };
			const auto a = any(), b = any();
			const auto far = [&](const std::array<float, 2> &at) { return std::hypot(at[0] - foe[0], at[1] - foe[2]); };
			return far(a) <= far(b) ? a : b;
		}
	}
	return std::nullopt;
}

}  // namespace socom::sim
