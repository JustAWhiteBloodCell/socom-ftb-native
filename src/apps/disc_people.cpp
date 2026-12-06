// Fills every mission of a disc with people and dresses each type of them. With "cells": the ground at every cell of every group; with "list": where
// everyone is.
#include <cmath>
#include <cstdio>
#include <set>
#include <string_view>

#include "assets/library.h"
#include "formats/names.h"
#include "game/open.h"
#include "sim/ai.h"
#include "sim/ai_way.h"
#include "sim/combat.h"
#include "sim/people.h"
#include "sim/rules.h"

using namespace socom;

int main(int argc, char **argv) {
	const std::string_view what = argc == 3 ? argv[2] : "";
	const bool cells = what == "cells", list = what == "list";
	if (argc != 2 && !cells && !list) {
		std::fprintf(stderr, "usage: disc_people IMAGE [cells|list]\n");
		return 2;
	}
	const auto directory = cache::userCacheDirectory();
	auto store = directory ? cache::Store::open(*directory) : std::unexpected(std::string("no cache directory"));
	auto library = store ? game::openLibrary(argv[1], std::move(*store)) : std::unexpected(disc::Error{disc::ErrorCode::Unsupported, store.error()});
	if (!library) {
		std::fprintf(stderr, "%s\n", library.error().message.c_str());
		return 1;
	}
	int missions = 0;
	std::size_t everyone = 0, bad = 0;
	for (const std::string &file : (*library)->files()) {
		const auto entries = (*library)->entries(file);
		if (!entries || entries->empty() || entries->front().type != "ISLE") {
			continue;
		}
		const auto mission = (*library)->mission(file);
		if (!mission) {
			if (mission.error().code != disc::ErrorCode::Unsupported) {
				std::printf("%s: %s\n", file.c_str(), mission.error().message.c_str());
				++bad;
			}
			continue;
		}
		const auto polygons = (*library)->collision(file, entries->front().index);
		if (!polygons) {
			std::printf("%s: %s\n", file.c_str(), polygons.error().message.c_str());
			++bad;
			continue;
		}
		++missions;
		const sim::Ground ground(*polygons);
		if (cells) {
			for (const formats::Mission::Group &group : mission->people.groups) {
				for (const auto &cell : group.cells) {
					std::printf("%s %s %d %d", file.c_str(), group.name.c_str(), cell[0], cell[1]);
					if (const auto place = sim::standingPlace(group, cell, mission->regions, ground)) {
						// And what is below it.
						std::optional<float> y = (*place)[1];
						for (int i = 0; i < 8 && y; ++i) {
							std::printf(" %.2f", static_cast<double>(*y));
							const auto support = ground.support((*place)[0], (*place)[2], *y - 1);
							y = support ? std::optional(support->feet) : std::nullopt;
						}
					}
					std::printf("\n");
				}
			}
			continue;
		}
		const auto ways = (*library)->ways(file);
		if (!ways) {
			std::printf("%s: %s\n", file.c_str(), ways.error().message.c_str());
			++bad;
			continue;
		}
		const auto people = sim::populate(mission->people, mission->regions, ground, 1, *ways);
		const auto arms = (*library)->arms(file);
		const sim::Arsenal arsenal = arms ? sim::arsenal(arms->characters, arms->firearms, sim::sideOf(mission->people)) : sim::Arsenal{};
		std::size_t hostile = 0, armed = 0, onWay = 0, patrols = 0, walk = 0;
		std::set<std::uint32_t> types;
		for (const sim::Person &person : people) {
			types.insert(person.type);
			const auto body = arsenal.bodies.find(person.type);
			const bool against = sim::hostile(arsenal, person), shoots = against && body->second.gun;
			hostile += against ? 1u : 0u;
			armed += shoots ? 1u : 0u;
			patrols += person.mind.route != sim::kNobody ? 1u : 0u;
			if (against && person.mind.route != sim::kNobody) {
				// On their own for a minute, beside a player who is dead.
				sim::State alone = sim::start(ground, person.position, 0);
				alone.people = {person};
				alone.player.health = 0;
				std::set<std::uint32_t> points;
				for (int i = 0; i < 3600; ++i) {
					sim::think(ground, *ways, arsenal, alone, mission->regions.routes);
					points.insert(alone.people[0].mind.point);
				}
				walk += points.size() > 1 ? 1u : 0u;
			}
			onWay += against && sim::wayTo(*ways, ground, person.position, person.position) ? 1u : 0u;
			if (list) {
				std::printf("  type %08x at %.2f %.2f %.2f heading %.1f points %.1f to %.0f\n", person.type, static_cast<double>(person.position[0]), static_cast<double>(person.position[1]),
							static_cast<double>(person.position[2]), static_cast<double>(person.yaw) * 57.29578,
							shoots ? static_cast<double>(body->second.gun->points) : 0, shoots ? static_cast<double>(body->second.gun->effective) : 0);
			}
		}
		std::size_t missing = 0, refused = 0;
		for (const std::uint32_t type : types) {
			const auto dressed = (*library)->person(file, type);
			if (!dressed) {
				std::printf("%s: type %08x: %s\n", file.c_str(), type, dressed.error().message.c_str());
				++bad;
				continue;
			}
			missing += dressed->missingTextures;
			for (const auto &[why, count] : dressed->refused) {
				refused += static_cast<std::size_t>(count);
				std::printf("  type %08x: %d times \"%s\"\n", type, count, why.c_str());
			}
		}
		const auto mate = (*library)->start(file, formats::nameHash("able2"));
		// The teammate, sent to what is seen from the start, all around.
		std::size_t sent = 0, there = 0, inTime = 0;
		const auto from = (*library)->start(file);
		for (int turn = 0; from && *from && mate && *mate && turn < 48; ++turn) {
			sim::State alone = sim::start(ground, (*from)->position, (*from)->heading);
			sim::Person person;
			person.name = formats::nameHash("able2");
			person.side = sim::kMateSide;
			person.position = (*mate)->position;
			if (const auto support = ground.support(person.position[0], person.position[2], person.position[1] + sim::rules::kClimb)) {
				person.position[1] = support->feet;
			}
			person.asleep = false;
			alone.people = {person};
			alone.player.yaw += static_cast<float>(turn % 16) * sim::rules::kHalfTurn / 8;
			alone.player.pitch = -0.15f + 0.1f * static_cast<float>(turn / 16);
			sim::tell(ground, alone, person.name, sim::Order::MoveTo);
			const sim::Mind &mind = alone.people[0].mind;
			if (!mind.sent) {
				continue;
			}
			++sent;
			for (int i = 0; i < 1800 && mind.sent; ++i) {
				sim::think(ground, *ways, arsenal, alone, {}, person.name);
			}
			inTime += mind.sent ? 0u : 1u;
			there += std::hypot(mind.place[0] - alone.people[0].position[0], mind.place[1] - alone.people[0].position[2]) < 20 ? 1u : 0u;
		}
		std::printf("%s: %zu people of %zu types, %zu textures missing, %zu refused, the teammate %s, %zu against the player, %zu of them armed, %zu on one of %zu maps of ways, %zu patrol %zu routes, %zu of them get on in a minute, the teammate is sent %zu times, stops %zu and is there %zu\n", file.c_str(), people.size(), types.size(), missing, refused,
					mate && *mate ? "has a place" : "has none", hostile, armed, onWay, ways->maps.size(), patrols, mission->regions.routes.size(), walk, sent, inTime, there);
		everyone += people.size();
	}
	std::printf("%d missions, %zu people, %zu could not be read\n", missions, everyone, bad);
	return bad == 0 ? 0 : 1;
}
