// Runs the simulation on a level and prints where the player is, for comparing with the game. Reads lines from standard input:
// how many steps, the stick's x and y as bytes, and L, R, triangle and right as 0 or 1.
#include <cstdio>
#include <cstdlib>
#include <fstream>

#include "assets/library.h"
#include "game/open.h"
#include "game/profile.h"
#include "sim/rules.h"
#include "sim/simulation.h"

using namespace socom;

int main(int argc, char **argv) {
	if (argc != 8 && argc != 9) {
		std::fprintf(stderr, "usage: sim_run IMAGE FILE X Y Z YAW STANCE [POLYGONS]\n");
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
	if (argc == 9) {
		// More to walk on, one polygon a line: how many corners, then the corners.
		std::ifstream in(argv[8]);
		for (std::size_t corners = 0; in >> corners && corners <= 8;) {
			formats::CollisionPolygon polygon;
			for (std::size_t i = 0; i < corners; ++i) {
				in >> polygon.corners.emplace_back()[0] >> polygon.corners.back()[1] >> polygon.corners.back()[2];
			}
			polygons->push_back(polygon);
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
	const auto number = [&](int i) { return std::strtof(argv[i], nullptr); };
	const int stance = std::atoi(argv[7]);
	if (stance < 0 || stance > 2) {
		return 2;
	}
	sim::State state = sim::start(ground, {number(3), number(4), number(5)}, number(6), static_cast<sim::Stance>(stance));
	int count = 0, x = 0, y = 0, strafe = 0, lock = 0, change = 0, look = 0;
	while (std::scanf("%d %d %d %d %d %d %d", &count, &x, &y, &strafe, &lock, &change, &look) == 7) {
		for (int i = 0; i < count; ++i) {
			sim::step(ground, *rules, state, {static_cast<std::uint8_t>(x), static_cast<std::uint8_t>(y), strafe != 0, lock != 0, change != 0, look != 0});
			const sim::Player &p = state.player;
			std::printf("%.4f %.4f %.4f %.4f %.5f %.4f %.4f %d %d\n", static_cast<double>(static_cast<float>(state.tick) * sim::rules::kStep), static_cast<double>(p.position[0]),
						static_cast<double>(p.position[1]), static_cast<double>(p.position[2]), static_cast<double>(p.yaw), static_cast<double>(p.velocity[0]), static_cast<double>(p.velocity[1]),
						static_cast<int>(p.stance), p.grounded);
		}
	}
	return 0;
}
