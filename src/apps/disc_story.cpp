// Runs the scripts of the missions of a disc, with a player who stays where the mission starts. With a level: what they come to. With
// "play": does what each objective asks for, as tools/harness/watch_gameplay_mission.py does in the game, until the mission is over.
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <string_view>

#include "assets/library.h"
#include "formats/names.h"
#include "sim/people.h"
#include "sim/rules.h"
#include "sim/story.h"

using namespace socom;

namespace {

using formats::Mission;

// Whether there was anything to do for a task.
bool fulfil(const sim::Story &story, const sim::Ground &ground, sim::State &state, const Mission::Task &task) {
	if (!state.variables.contains(task.variable) || sim::value(state, task.variable) == 1) {
		return false;
	}
	switch (task.kind) {
	case 2:
	case 3:
		for (sim::Person &person : state.people) {
			person.restrained = person.restrained || person.group == task.group;
		}
		return true;
	case 11:
		for (sim::Person &person : state.people) {
			for (const std::size_t area : task.areas) {
				if (std::ranges::contains(story.mission.areas[area].groups, person.group)) {
					person.health = 0;
				}
			}
		}
		return true;
	case 12:
		for (const std::uint32_t number : task.regions) {
			if (const auto *region = sim::regionOf(story, number); region != nullptr && region->map < story.regions.maps.size()) {
				const auto &map = story.regions.maps[region->map];
				const auto middle = [&](std::size_t axis, std::size_t i) {
					return map.low[axis] + (static_cast<float>(region->first[i]) + static_cast<float>(region->across[i]) / 2) * formats::Regions::kCell;
				};
				const auto support = ground.support(middle(0, 0), middle(2, 1), map.high[1]);
				state.player.position = {middle(0, 0), support ? support->feet : map.low[1], middle(2, 1)};
				return true;
			}
		}
		return false;
	case 0: {
		// What its script waits for is not looked into: everyone who is hostile dies.
		bool some = false;
		for (sim::Person &person : state.people) {
			const bool single = std::ranges::any_of(story.mission.tasks, [&](const Mission::Task &other) { return (other.kind == 2 || other.kind == 3) && other.group == person.group; });
			some |= !single && person.group != sim::kNoGroup && person.health > 0;
			person.health = single || person.group == sim::kNoGroup ? person.health : 0;
		}
		return some;
	}
	default:
		// With hands: not in the engine yet.
		state.variables[task.variable] = 1;
		return true;
	}
}

void playThrough(const sim::Story &story, const sim::Ground &ground, sim::State &state, sim::Skipped &skipped) {
	const auto wait = [&](int seconds) {
		for (int i = 0; i < 60 * seconds; ++i) {
			sim::step(story, state, skipped);
		}
	};
	wait(2);
	for (int round = 0; round < 60 && !sim::over(state); ++round) {
		bool did = false;
		for (std::size_t i = 0; i < story.mission.objectives.size() && !did; ++i) {
			const Mission::Objective &objective = story.mission.objectives[i];
			if (sim::standing(story, state, i) != sim::Standing::Active || !objective.primary) {
				continue;
			}
			for (const auto &set : objective.sets) {
				for (const std::size_t task : set) {
					did |= fulfil(story, ground, state, story.mission.tasks[task]);
				}
			}
			if (did) {
				wait(5);
				std::printf(" %zu%c", i, "-a!x"[static_cast<std::size_t>(sim::standing(story, state, i))]);
			}
		}
		// Some are only found out about by doing something for them.
		for (std::size_t i = 0; i < story.mission.objectives.size() && !did; ++i) {
			if (sim::standing(story, state, i) == sim::Standing::Waiting && story.mission.objectives[i].primary) {
				for (const auto &set : story.mission.objectives[i].sets) {
					for (const std::size_t task : set) {
						const Mission::Task &one = story.mission.tasks[task];
						const bool person = one.kind == 2 || one.kind == 3;
						did |= person && std::ranges::any_of(state.people, [&](const sim::Person &p) { return p.group == one.group && !p.restrained; }) && fulfil(story, ground, state, one);
					}
				}
			}
		}
		wait(did ? 5 : 12);
	}
	std::printf(" %s\n", sim::over(state) ? "OVER" : "not over");
}

}  // namespace

int main(int argc, char **argv) {
	const bool play = argc == 3 && std::string_view(argv[2]) == "play";
	if (argc != 2 && argc != 4 && !play) {
		std::fprintf(stderr, "usage: disc_story IMAGE [play | LEVEL SECONDS]\n  With a level it prints the variables and where the scripts are after so many seconds.\n");
		return 2;
	}
	const auto directory = cache::userCacheDirectory();
	auto store = directory ? cache::Store::open(*directory) : std::unexpected(std::string("no cache directory"));
	auto library = store ? assets::Library::open(argv[1], std::move(*store)) : std::unexpected(disc::Error{disc::ErrorCode::Unsupported, store.error()});
	if (!library) {
		std::fprintf(stderr, "%s\n", library.error().message.c_str());
		return 1;
	}
	const double seconds = argc == 4 ? std::strtod(argv[3], nullptr) : 60;
	int bad = 0, missions = 0;
	for (const std::string &file : (*library)->files()) {
		const auto entries = (*library)->entries(file);
		if (!entries || entries->empty() || entries->front().type != "ISLE" || (argc == 4 && !file.contains(argv[2]))) {
			continue;
		}
		auto population = (*library)->mission(file);
		if (!population && population.error().code == disc::ErrorCode::Unsupported) {
			continue;
		}
		auto scripts = population ? (*library)->scripts(file) : std::unexpected(population.error());
		const auto polygons = (*library)->collision(file, entries->front().index);
		const auto start = (*library)->start(file);
		if (!scripts || !polygons || !start) {
			std::printf("%s: %s\n", file.c_str(), (!scripts ? scripts.error() : !polygons ? polygons.error() : start.error()).message.c_str());
			++bad;
			continue;
		}
		++missions;
		const sim::Ground ground(*polygons);
		const sim::Story story{std::move(population->people), std::move(population->regions), std::move(scripts->scripts), std::move(scripts->variables)};
		sim::State state;
		if (*start) {
			state = sim::start(ground, (*start)->position, (*start)->heading);
		}
		state.people = sim::populate(story.mission, story.regions, ground, 1);
		sim::begin(story, state);
		sim::Skipped skipped;
		if (play) {
			std::printf("%s:", file.c_str());
			playThrough(story, ground, state, skipped);
		}
		for (double at = 0; at < seconds && !play; at += static_cast<double>(sim::rules::kStep)) {
			sim::step(story, state, skipped);
		}
		std::size_t running = 0;
		for (const sim::ScriptState &script : state.scripts) {
			running += script.running ? 1u : 0u;
		}
		std::printf("%s: %zu scripts, %zu running, %zu variables, %s;", file.c_str(), state.scripts.size(), running, state.variables.size(), sim::fits(story, state) ? "fits" : "DOES NOT FIT");
		for (std::size_t i = 0; i < story.mission.objectives.size(); ++i) {
			std::printf("%c", "-a!x"[static_cast<std::size_t>(sim::standing(story, state, i))]);
		}
		std::printf("; skipped");
		for (const auto &[number, count] : skipped) {
			std::printf(" %02x:%llu", number, static_cast<unsigned long long>(count));
		}
		std::printf("\n");
		if (argc == 4) {
			for (const auto &[name, value] : state.variables) {
				std::printf("variable %08x %x\n", name, value);
			}
			for (std::size_t i = 0; i < state.scripts.size(); ++i) {
				for (std::size_t k = 0; k < state.scripts[i].blocks.size(); ++k) {
					const sim::ScriptState::Block &block = state.scripts[i].blocks[k];
					std::printf("block %zu %08x %zu %d %d %u\n", i, story.scripts[i].name, k, state.scripts[i].running ? 1 : 0, static_cast<int>(block.status), block.position);
				}
			}
		}
	}
	std::printf("%d missions, %d could not be read\n", missions, bad);
	return bad == 0 ? 0 : 1;
}
