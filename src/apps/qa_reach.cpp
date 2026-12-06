// Finds where a player who walks about a level, as far as the engine lets them, can drop into nothing or climb to an
// odd height. For QA: a flood over the places that can be walked to, by stepping in eight directions from each.
// usage: qa_reach IMAGE FILE X Y Z [MOST_PLACES]
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <map>
#include <set>
#include <string>
#include <tuple>
#include <vector>
#include <array>

#include "assets/library.h"
#include "game/open.h"
#include "game/profile.h"
#include "sim/rules.h"
#include "sim/simulation.h"

using namespace socom;

namespace {

constexpr float kCell = 4;     // of places that count as one
constexpr float kLayer = 3;    // heights that count as one
constexpr int kStepsAhead = 14;  // steps of a move
constexpr int kSettle = 1500;  // steps to fall in

using Key = std::tuple<int, int, int>;

Key keyOf(const sim::Vector &at) {
	return {static_cast<int>(std::floor(at[0] / kCell)), static_cast<int>(std::floor(at[2] / kCell)), static_cast<int>(std::floor(at[1] / kLayer))};
}

}  // namespace

int main(int argc, char **argv) {
	if (argc < 6) {
		std::fprintf(stderr, "usage: qa_reach IMAGE FILE X Y Z [MOST_PLACES [X,Y,Z]...]\n");
		return 2;
	}
	const auto directory = cache::userCacheDirectory();
	auto store = directory ? cache::Store::open(*directory) : std::unexpected(std::string());
	auto library = store ? game::openLibrary(argv[1], std::move(*store)) : std::unexpected(disc::Error{});
	const auto entries = library ? (*library)->entries(argv[2]) : std::unexpected(disc::Error{});
	auto polygons = entries && !entries->empty() ? (*library)->collision(argv[2], entries->front().index) : std::unexpected(disc::Error{});
	if (!polygons) {
		std::fprintf(stderr, "no collision: %s\n", polygons.error().message.c_str());
		return 1;
	}
	float floor = 1e30f;
	for (const auto &polygon : *polygons) {
		for (const auto &corner : polygon.corners) {
			floor = std::min(floor, corner[1]);
		}
	}
	const auto id = (*library)->discId();
	const auto profile = id ? game::profileFor(*id) : std::unexpected(id.error());
	const auto rules = profile ? (*profile)->rules() : std::unexpected(profile.error());
	if (!rules) {
		std::fprintf(stderr, "%s\n", rules.error().message.c_str());
		return 1;
	}
	const sim::Ground ground(*polygons);
	// Cells of the maps of ways at places that are asked about, to see whether being off them is what the game minds.
	if (const auto ways = (*library)->ways(argv[2])) {
		for (int i = 7; i < argc; ++i) {
			float x = 0, y = 0, z = 0;
			std::sscanf(argv[i], "%f,%f,%f", &x, &y, &z);
			const auto below = ground.support(x, z, y);
			std::printf("at %.0f %.0f %.0f: ground %s %.1f;", static_cast<double>(x), static_cast<double>(y), static_cast<double>(z), below ? "at" : "none", below ? static_cast<double>(below->feet) : 0.0);
			for (const auto &map : ways->maps) {
				const auto cx = static_cast<std::int64_t>(std::floor((x - map.low[0]) / formats::AiGrid::kCell)), cz = static_cast<std::int64_t>(std::floor((z - map.low[2]) / formats::AiGrid::kCell));
				std::printf(" [map x %.0f..%.0f z %.0f..%.0f: cell %02x kind %u]", static_cast<double>(map.low[0]), static_cast<double>(map.high[0]), static_cast<double>(map.low[2]), static_cast<double>(map.high[2]), map.at(cx, cz), map.kindAt(cx, cz));
			}
			std::printf("\n");
			if (const auto about = (*library)->mission(argv[2])) {
				for (const auto &region : about->regions.regions) {
					const auto &map = about->regions.maps[region.map];
					const float cx = (x - map.low[0]) / formats::Regions::kCell, cz = (z - map.low[2]) / formats::Regions::kCell;
					if (cx >= static_cast<float>(region.first[0]) && cx < static_cast<float>(region.first[0] + region.across[0]) && cz >= static_cast<float>(region.first[1]) && cz < static_cast<float>(region.first[1] + region.across[1])) {
						std::printf("    in region %s (%u)\n", region.name.c_str(), region.number);
					}
				}
			}
		}
	}
	// The mission's own maps, to say how far out of them a player gets.
	std::vector<std::pair<std::array<float, 3>, std::array<float, 3>>> maps;
	if (const auto about = (*library)->mission(argv[2])) {
		for (const auto &map : about->regions.maps) {
			maps.emplace_back(map.low, map.high);
			std::printf("map %zu: x %.0f to %.0f, y %.0f to %.0f, z %.0f to %.0f\n", maps.size(), static_cast<double>(map.low[0]), static_cast<double>(map.high[0]), static_cast<double>(map.low[1]),
						static_cast<double>(map.high[1]), static_cast<double>(map.low[2]), static_cast<double>(map.high[2]));
		}
	}
	if (const auto about = (*library)->mission(argv[2]); about && argc == 7 && std::string(argv[6]) == "regions") {
		for (const auto &region : about->regions.regions) {
			const auto &map = about->regions.maps[region.map];
			std::printf("region %s (%u) map %zu: x %.0f to %.0f, z %.0f to %.0f\n", region.name.c_str(), region.number, region.map,
						static_cast<double>(map.low[0] + static_cast<float>(region.first[0]) * formats::Regions::kCell), static_cast<double>(map.low[0] + static_cast<float>(region.first[0] + region.across[0]) * formats::Regions::kCell),
						static_cast<double>(map.low[2] + static_cast<float>(region.first[1]) * formats::Regions::kCell), static_cast<double>(map.low[2] + static_cast<float>(region.first[1] + region.across[1]) * formats::Regions::kCell));
		}
		return 0;
	}
	const auto inside = [&](const sim::Vector &at) {
		return std::ranges::any_of(maps, [&](const auto &map) { return at[0] >= map.first[0] && at[0] < map.second[0] && at[2] >= map.first[2] && at[2] < map.second[2]; });
	};
	std::size_t outside = 0;
	const std::size_t most = argc >= 7 && std::string(argv[6]) != "regions" ? static_cast<std::size_t>(std::atol(argv[6])) : 300000;
	sim::State first = sim::start(ground, {std::strtof(argv[3], nullptr), std::strtof(argv[4], nullptr), std::strtof(argv[5], nullptr)}, 0);
	for (int i = 0; i < kSettle && !first.player.grounded; ++i) {
		sim::step(ground, *rules, first, {});
	}
	std::deque<sim::State> open{first};
	std::set<Key> seen{keyOf(first.player.position)};
	std::map<std::tuple<int, int>, std::pair<sim::Vector, float>> drops;  // with the direction, a yaw  // where one falls into nothing, by place of 20
	std::array<float, 3> low{1e30f, 1e30f, 1e30f}, high{-1e30f, -1e30f, -1e30f};
	std::size_t places = 0;
	while (!open.empty() && places < most) {
		const sim::State from = std::move(open.front());
		open.pop_front();
		++places;
		for (int d = 0; d < 8; ++d) {
			sim::State state = from;
			state.player.yaw = static_cast<float>(d) * 3.14159265f / 4;
			state.player.velocity = {};
			for (int i = 0; i < kStepsAhead; ++i) {
				sim::step(ground, *rules, state, {128, 0});
			}
			sim::State settled = state;
			for (int i = 0; i < kSettle && !settled.player.grounded; ++i) {
				sim::step(ground, *rules, settled, {});
			}
			const sim::Vector at = settled.player.position;
			for (int axis = 0; axis < 3; ++axis) {
				low[static_cast<std::size_t>(axis)] = std::min(low[static_cast<std::size_t>(axis)], at[static_cast<std::size_t>(axis)]);
				high[static_cast<std::size_t>(axis)] = std::max(high[static_cast<std::size_t>(axis)], at[static_cast<std::size_t>(axis)]);
			}
			if (settled.player.grounded && !maps.empty() && !inside(at)) {
				++outside;
			}
			if (!std::isfinite(at[1]) || at[1] < floor - 1) {
				const auto place = std::tuple{static_cast<int>(std::floor(from.player.position[0] / 20)), static_cast<int>(std::floor(from.player.position[2] / 20))};
				drops.emplace(place, std::pair{from.player.position, state.player.yaw});
				continue;
			}
			if (seen.insert(keyOf(at)).second) {
				open.push_back(std::move(settled));
			}
		}
	}
	std::printf("%zu places, %zu left to look at; reached x %.0f to %.0f, y %.0f to %.0f, z %.0f to %.0f; lowest ground %.1f\n", places, open.size(), static_cast<double>(low[0]), static_cast<double>(high[0]),
				static_cast<double>(low[1]), static_cast<double>(high[1]), static_cast<double>(low[2]), static_cast<double>(high[2]), static_cast<double>(floor));
	std::printf("%zu places reached are outside the maps' x and z\n", outside);
	std::printf("%zu places of 20 from which a step drops into nothing:\n", drops.size());
	for (const auto &[place, drop] : drops) {
		const auto &at = drop.first;
		std::printf("  %.1f %.1f %.1f yaw %.0f%s\n", static_cast<double>(at[0]), static_cast<double>(at[1]), static_cast<double>(at[2]), static_cast<double>(drop.second * 180 / 3.14159265f), maps.empty() || inside(at) ? " in the maps" : "");
	}
	return 0;
}
