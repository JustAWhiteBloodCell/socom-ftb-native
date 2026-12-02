#include "sim/concealment.h"

#include <algorithm>
#include <array>
#include <cmath>

#include "formats/names.h"

namespace socom::sim {

namespace {

// The map whose box has the feet, and the cell they are in.
struct Found {
	const formats::AiGrid::Map *map = nullptr;
	std::int64_t x = 0, z = 0;
	float u = 0, v = 0;  // where in the cell, 0 to 1 along x and z
};

std::optional<Found> cellOf(const formats::AiGrid &grid, const Vector &feet) {
	for (const formats::AiGrid::Map &map : grid.maps) {
		if (feet[0] < map.low[0] || feet[0] >= map.high[0] || feet[2] < map.low[2] || feet[2] >= map.high[2] || feet[1] < map.low[1] - formats::AiGrid::kCell ||
			feet[1] > map.high[1] + formats::AiGrid::kCell) {
			continue;
		}
		const float x = (feet[0] - map.low[0]) / formats::AiGrid::kCell, z = (feet[2] - map.low[2]) / formats::AiGrid::kCell;
		const float cx = std::floor(x), cz = std::floor(z);
		return Found{&map, static_cast<std::int64_t>(cx), static_cast<std::int64_t>(cz), x - cx, z - cz};
	}
	return std::nullopt;
}

// Of the limits of each part, in the order of Parts.
constexpr std::array<std::array<float, 2>, 8> kLimits{{{-0.3f, 0.3f}, {-0.1f, 0.4f}, {0, 0.4f}, {-0.2f, 0.2f}, {-0.15f, 0.15f}, {-1, 1}, {0, 0.8f}, {0, 0.2f}}};

float between(std::size_t part, float factor) { return kLimits[part][0] + factor * (kLimits[part][1] - kLimits[part][0]); }

}  // namespace

Hiding::Light lightOfLevel(std::string_view directory) {
	if (directory.contains("HEROIN_COMPLEX")) {
		return Hiding::Light::Roofed;
	}
	return directory.contains("POPPY_FIELD") ? Hiding::Light::Whole : Hiding::Light::Map;
}

std::optional<float> lightAt(const formats::AiGrid &grid, const Vector &feet, Hiding::Light light) {
	constexpr float kWhole = 0.98f, kDarkest = 3, kByte = 127;
	if (light == Hiding::Light::Whole) {
		return 1.0f;
	}
	const auto at = cellOf(grid, feet);
	if (!at || !at->map->shadeAt(at->x, at->z)) {
		return std::nullopt;
	}
	// The cell and the three nearest, each weighed by how near the place is to its middle along x and z.
	const auto weight = [](float in) { return in <= 0.5f ? std::pair{in + 0.5f, -1} : std::pair{1.5f - in, 1}; };
	const auto [wx, dx] = weight(at->u);
	const auto [wz, dz] = weight(at->v);
	float sum = 0, weights = 0;
	for (const auto &[ox, oz, w] : std::array<std::tuple<int, int, float>, 4>{{{0, 0, wx * wz}, {dx, 0, (1 - wx) * wz}, {0, dz, wx * (1 - wz)}, {dx, dz, (1 - wx) * (1 - wz)}}}) {
		if (const auto shade = at->map->shadeAt(at->x + ox, at->z + oz)) {
			const bool roofed = light == Hiding::Light::Roofed && at->map->roofedAt(at->x + ox, at->z + oz);
			sum += w * (roofed ? kDarkest : static_cast<float>(*shade));
			weights += w;
		}
	}
	const float dark = std::clamp((weights < kWhole ? sum / weights : sum) / kDarkest, 0.0f, 1.0f);
	// Through the byte that lights the character.
	return 1 - std::trunc(kByte * (1 - dark)) / kByte;
}

float groundAt(const formats::AiGrid &grid, const Vector &feet) {
	const auto at = cellOf(grid, feet);
	switch (at ? at->map->kindAt(at->x, at->z) : formats::AiGrid::kNoKind) {
	case 4: return 0.5f;
	case 5: return 1;
	case 8: return 0.25f;
	default: return 0;
	}
}

float concealmentOf(const Parts &parts) {
	constexpr float kQuickest = 50, kRow = 0.14f;
	constexpr std::uint32_t kHardest = 7;
	constexpr std::array<float, 3> kStances{0, 0.75f, 1};
	const std::uint32_t row = std::min(parts.difficulty, kHardest);
	const float hard = row == kHardest ? 1 : kRow * static_cast<float>(row);
	const std::array<float, 8> factors{parts.own,
									   parts.light,
									   parts.ground,
									   1 - std::clamp(parts.speed / kQuickest, 0.0f, 1.0f),
									   kStances[static_cast<std::size_t>(parts.stance)],
									   std::clamp(parts.level, 0.0f, 1.0f),
									   0,
									   1 - hard};
	float sum = 0;
	for (std::size_t i = 0; i < factors.size(); ++i) {
		sum += between(i, factors[i]);
	}
	return std::clamp(sum, 0.0f, 1.0f);
}

void hide(const Hiding &hiding, const formats::AiGrid &grid, State &state, float seconds) {
	constexpr float kRise = 0.25f;
	const std::uint32_t difficulty = state.scripts.variable(formats::nameHash("ai_difficulty"));
	const auto update = [&](Concealment &shown, const Vector &feet, float own, float speed, Stance stance) {
		// Where the map has no cell, the last place that had one counts.
		if (lightAt(grid, feet, hiding.light)) {
			shown.mapped = {feet[0], feet[2]};
			shown.feet = feet[1];
			shown.known = true;
		}
		const Vector place = shown.known ? Vector{shown.mapped[0], shown.feet, shown.mapped[1]} : feet;
		const float goes = concealmentOf({own, lightAt(grid, place, hiding.light).value_or(0), groundAt(grid, place), speed, stance, hiding.level, difficulty});
		shown.shown = goes < shown.shown ? goes : std::min(goes, shown.shown + kRise * seconds);
	};
	const Player &p = state.player;
	update(state.player.concealment, p.position, hiding.player, std::sqrt(p.velocity[0] * p.velocity[0] + p.velocity[1] * p.velocity[1] + p.fall * p.fall), p.stance);
	for (Person &one : state.people) {
		if (one.health <= 0) {
			continue;
		}
		const auto own = hiding.types.find(one.type);
		update(one.concealment, one.position, own == hiding.types.end() ? 0 : own->second, one.mind.going ? one.mind.speed : 0, one.stance);
	}
}

}  // namespace socom::sim
