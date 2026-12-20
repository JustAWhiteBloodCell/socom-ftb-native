// Runs the scripts of the missions of a disc, with a player who stays where the mission starts. With a level: what they come to. With
// "dynamic": plays the primary objectives of some dynamic missions of every place. With "course": takes the steps that the harness took in the game, and compares what comes of them. With "hands": stands by everything that is done by hand and does it with the buttons.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <set>
#include <string_view>

#include "acts.h"
#include "disc_course.h"
#include "game/open.h"
#include "game/profile.h"
#include "results.h"
#include "assets/library.h"
#include "formats/names.h"
#include "sim/action.h"
#include "sim/people.h"
#include "sim/rules.h"
#include "sim/story.h"

using namespace socom;

namespace {

using formats::Mission;

// Words of commands on the disc.
std::size_t words(const formats::Command &command) {
	std::size_t out = 1 + command.operands.size();
	for (const formats::Command &condition : command.conditions) {
		out += words(condition);
	}
	return out;
}

// Which command a block is at: the WAIT that it waits for, or else what is next.
std::size_t waitsAt(const formats::Block &block, const script::Thread &thread) {
	const bool waits = thread.wait != 0 && thread.at > 0 && block.commands[thread.at - 1].is(formats::Op::Wait);
	const bool calls = thread.waitsFor != 0 && thread.at > 0;
	return thread.at - (waits || calls ? 1u : 0u);
}

std::size_t wordsBefore(const formats::Block &block, std::size_t command) {
	std::size_t out = 0;
	for (std::size_t i = 0; i < command; ++i) {
		out += words(block.commands[i]);
	}
	return out;
}

// Whether a task is done by the buttons alone, from some place around it where the player can stand.
bool withHands(const sim::Story &story, const sim::Ground &ground, const sim::Rules &rules, const sim::State &from, std::size_t number) {
	const Mission::Task &task = story.mission.tasks[number];
	const bool photo = task.kind == 6, person = task.kind == 2 || task.kind == 3;
	const auto who = std::ranges::find(from.people, task.group, &sim::Person::group);
	const auto node = story.places.find(task.node);
	if (person ? who == from.people.end() : node == story.places.end()) {
		return false;
	}
	const sim::Vector place = person ? who->position : node->second;
	constexpr float kTurn = 2 * sim::rules::kHalfTurn;
	for (const float away : photo ? std::array{30.0f, 45.0f, 60.0f, 80.0f} : std::array{10.0f, 14.0f, 18.0f, 22.0f}) {
		for (int k = 0; k < 24; ++k) {
			const float angle = kTurn * static_cast<float>(k) / 24;
			const float x = place[0] - away * std::sin(angle), z = place[2] - away * std::cos(angle);
			const auto support = ground.support(x, z, place[1] + 5);
			if (!support || std::abs(support->feet - place[1]) > 25 || ground.clear({x, support->feet, z}) != std::array{0.0f, 0.0f}) {
				continue;
			}
			sim::State state = from;
			if (task.kind == 2) {
				state.people[static_cast<std::size_t>(who - from.people.begin())].surrendered = true;  // as after enough blows
			}
			// With what is found under the reticle, or where one picks up.
			const float right = person ? 0 : task.kind == 5 ? sim::rules::kPickRight : sim::rules::kEyeRight;
			state.player = sim::start(ground, {x, support->feet + 1, z}, angle + std::asin(right / away)).player;
			if (photo) {
				state.player.binoculars = state.player.freeLook = true;
				const sim::Vector eye = sim::eyeOf(state.player, sim::eyeHeight(state.player));
				state.player.pitch = std::atan2(place[1] - eye[1], std::hypot(place[0] - eye[0], place[2] - eye[2]));
			}
			sim::Skipped skipped;
			const auto go = [&](const sim::Input &input, int steps) {
				for (int i = 0; i < steps; ++i) {
					sim::step(ground, rules, state, input);
					sim::act(ground, rules, story, state, input);
					sim::step(story, rules, state, skipped, &ground);
				}
			};
			sim::Input press;
			(photo ? press.circle : press.reload) = true;
			go(press, 5);
			go({}, task.kind == 8 ? 900 : 200);  // a satchel takes 11.6 s
			if (sim::value(state, task.variable) == 1) {
				return true;
			}
		}
	}
	return false;
}

// All that can ever be done, whether or not it can yet.
void handsOn(const sim::Story &story, const sim::Ground &ground, const sim::Rules &rules, sim::State from) {
	for (const Mission::Objective &objective : story.mission.objectives) {
		if (objective.possible != 0) {
			from.scripts.set(objective.possible, 1);
		}
	}
	std::map<std::uint32_t, std::array<int, 2>> found;
	std::string missing;
	for (std::size_t i = 0; i < story.mission.tasks.size(); ++i) {
		const Mission::Task &task = story.mission.tasks[i];
		if ((task.kind != 2 && task.kind != 3 && task.kind != 5 && task.kind != 6 && task.kind != 8) || !from.scripts.variables.contains(task.variable) || sim::value(from, task.variable) != 0) {
			continue;
		}
		// Of an objective that is settled nothing is done any more, as of the hostages one mission begins with.
		const bool settled = std::ranges::any_of(story.mission.objectives, [&](const Mission::Objective &one) {
			return sim::value(from, one.variable) != 0 && std::ranges::any_of(one.sets, [&](const std::vector<std::size_t> &set) { return std::ranges::contains(set, i); });
		});
		if (settled) {
			continue;
		}
		const bool done = withHands(story, ground, rules, from, i);
		found[task.kind][0] += done ? 1 : 0;
		++found[task.kind][1];
		missing += done ? "" : " " + std::to_string(i);
	}
	std::printf(" by hand");
	for (const auto &[kind, counts] : found) {
		std::printf(", kind %u %d of %d", kind, counts[0], counts[1]);
	}
	std::printf("%s%s\n", missing.empty() ? "" : "; not", missing.c_str());
}

}  // namespace

int main(int argc, char **argv) {
	const bool hands = argc == 3 && std::string_view(argv[2]) == "hands";
	const bool dynamic = (argc == 3 || argc == 4) && std::string_view(argv[2]) == "dynamic";
	const bool course = argc == 3 && std::string_view(argv[2]) == "course";
	if (argc != 2 && argc != 4 && !hands && !course && !dynamic) {
		std::fprintf(stderr, "usage: disc_story IMAGE [hands | course | dynamic [LEVEL] | LEVEL SECONDS]\n  With a level it prints the variables and where the scripts are after so many seconds.\n");
		return 2;
	}
	const auto directory = cache::userCacheDirectory();
	auto store = directory ? cache::Store::open(*directory) : std::unexpected(std::string("no cache directory"));
	auto library = store ? game::openLibrary(argv[1], std::move(*store)) : std::unexpected(disc::Error{disc::ErrorCode::Unsupported, store.error()});
	if (!library) {
		std::fprintf(stderr, "%s\n", library.error().message.c_str());
		return 1;
	}
	const auto id = (*library)->discId();
	const auto profile = id ? game::profileFor(*id) : std::unexpected(id.error());
	const auto rules = profile ? (*profile)->rules() : std::unexpected(profile.error());
	if (!rules) {
		std::fprintf(stderr, "%s\n", rules.error().message.c_str());
		return 1;
	}
	(*library)->setDynamic(dynamic);
	const double seconds = argc == 4 ? std::strtod(argv[3], nullptr) : 60;
	int bad = 0, missions = 0, otherwise = 0;
	for (const std::string &file : (*library)->files()) {
		const auto entries = (*library)->entries(file);
		if (!entries || entries->empty() || entries->front().type != "ISLE" || (course && !hasCourse(file)) || (argc == 4 && !file.contains(argv[dynamic ? 3 : 2]))) {
			continue;
		}
		auto population = (*library)->mission(file);
		if (!population && population.error().code == disc::ErrorCode::Unsupported) {
			continue;
		}
		auto scripts = population ? (*library)->scripts(file) : std::unexpected(population.error());
		const auto all = (*library)->usables(file);
		const std::vector<formats::Usable> doors = all ? *all : std::vector<formats::Usable>{};
		const auto apart = scripts ? sim::switchable(population->people, scripts->program, doors) : std::set<std::uint32_t>{};
		const auto polygons = (*library)->collision(file, entries->front().index, apart);
		auto nodes = (*library)->apart(file, entries->front().index, apart);
		const auto start = (*library)->start(file);
		auto places = (*library)->places(file, entries->front().index);
		if (!scripts || !polygons || !start || !places) {
			std::printf("%s: %s\n", file.c_str(), (!scripts ? scripts.error() : !polygons ? polygons.error() : !start ? start.error() : places.error()).message.c_str());
			++bad;
			continue;
		}
		++missions;
		const sim::Ground ground(*polygons);
		if (!nodes) {
			std::printf("%s: %s\n", file.c_str(), nodes.error().message.c_str());
			++bad;
			continue;
		}
		sim::Story story{std::move(population->people), std::move(population->regions), std::move(scripts->program), std::move(scripts->variables), std::move(*places), {}};
		auto usables = (*library)->usables(file);
		if (!usables) {
			std::printf("%s: %s\n", file.c_str(), usables.error().message.c_str());
			++bad;
			continue;
		}
		story.nodes = std::move(*nodes);
		story.acts = apps::acts(**library, sim::actions(story.program));
		story.usables = sim::meaningful(story.mission, story.program, *usables);
		if (auto ways = (*library)->ways(file)) {
			story.ways = std::move(*ways);
		}
		sim::State state;
		const formats::Mission whole = story.mission;
		const auto &named = whole.named;
		const auto first = *start ? *start : named.size() > whole.team.player ? std::optional(sim::placingOf(named[whole.team.player], story.regions)) : std::nullopt;
		if (first) {
			state = sim::start(ground, first->position, first->heading);
		}
		if (dynamic) {
			constexpr std::uint64_t kSeeds = 12;
			std::printf("%s:\n", file.c_str());
			for (std::uint64_t seed = 1; seed <= kSeeds; ++seed) {
				sim::Story made = story;
				made.mission = sim::makeUp(whole, seed);
				made.usables = sim::meaningful(made.mission, made.program, *usables);
				sim::State run = first ? sim::start(ground, first->position, first->heading) : sim::State{};
				run.people = sim::populate(made.mission, made.regions, ground, seed);
				run.random = seed;
				otherwise += takeDynamic(made, *rules, ground, run);
			}
			continue;
		}
		state.people = sim::populate(story.mission, story.regions, ground, 1);
		// The teammate, about whom scripts ask. Where they stand does not matter here.
		sim::Person mate{formats::nameHash("able2"), 0, state.player.position, 0};
		mate.side = sim::kMateSide;
		mate.asleep = false;
		state.people.insert(state.people.begin(), mate);
		sim::begin(story, state);
		sim::Skipped skipped;
		if (course) {
			std::printf("%s:\n", file.c_str());
			otherwise += takeCourse(file, story, *rules, ground, state, skipped);
			// What the page of results would show, in the order of its names; grades as numbers.
			const apps::Statistics shown = apps::statistics(story, state);
			std::printf("  results:");
			for (const std::uint16_t count : shown.counts) {
				std::printf(" %u", unsigned{count});
			}
			std::printf(" %u/%u;", unsigned{shown.crosstalk[0]}, unsigned{shown.crosstalk[1]});
			for (const std::uint8_t grade : shown.grades) {
				std::printf(" %u", unsigned{grade});
			}
			std::printf("\n");
			continue;
		}
		if (hands) {
			for (int i = 0; i < 120; ++i) {
				sim::skipScene(story, state);
				sim::step(story, *rules, state, skipped, &ground);
			}
			std::printf("%s:", file.c_str());
			handsOn(story, ground, *rules, state);
			continue;
		}
		for (double at = 0; at < seconds; at += static_cast<double>(sim::rules::kStep)) {
			sim::step(story, *rules, state, skipped, &ground);
		}
		std::set<std::uint32_t> running;
		for (const script::Thread &thread : state.scripts.threads) {
			running.insert(thread.script);
		}
		std::printf("%s: %zu scripts, %zu running, %zu variables, %u problems, %s;", file.c_str(), story.program.scripts.size(), running.size(), state.scripts.variables.size(), state.scripts.problems,
					sim::fits(story, state) ? "fits" : "DOES NOT FIT");
		for (std::size_t i = 0; i < story.mission.objectives.size(); ++i) {
			std::printf("%c", "-a!x"[static_cast<std::size_t>(sim::standing(story, state, i))]);
		}
		std::printf("; skipped");
		for (const auto &[number, count] : skipped) {
			std::printf(" %02x:%llu", number, static_cast<unsigned long long>(count));
		}
		std::printf("\n");
		if (argc == 4) {
			for (const sim::Person &person : state.people) {
				std::printf("person %08x\n", person.name);
			}
			const std::set<std::uint32_t> unseen = sim::unseen(story, state), choice = sim::findable(story.mission);
			for (const auto &[node, one] : story.nodes) {
				const bool switched = std::ranges::contains(state.switched, node, &sim::Switched::node);
				std::printf("node %08x %d %s\n", node, unseen.contains(node) ? 0 : 1, choice.contains(node) ? "choice" : switched ? "switched" : "as it began");
				if (const auto place = story.places.find(node); place != story.places.end()) {
					std::printf("place %08x %.1f %.1f %.1f\n", node, static_cast<double>(place->second[0]), static_cast<double>(place->second[1]), static_cast<double>(place->second[2]));
				}
			}
			for (const auto &[name, value] : state.scripts.variables) {
				std::printf("variable %08x %x\n", name, value);
			}
			for (const sim::Painted &cell : state.painted) {
				std::printf("painted %u %u %u %u\n", cell.map, cell.x, cell.z, cell.kind);
			}
			for (std::uint32_t i = 0; i < story.program.scripts.size(); ++i) {
				const formats::Script &script = story.program.scripts[i];
				for (std::uint32_t k = 0; k < script.blocks.size(); ++k) {
					const auto thread = std::ranges::find_if(state.scripts.threads, [&](const script::Thread &one) { return one.script == i && one.block == k; });
					std::printf("block %u %08x %u %d %d %zu\n", i, script.name, k, running.contains(i) ? 1 : 0, thread != state.scripts.threads.end() ? 1 : 0,
								thread != state.scripts.threads.end() ? wordsBefore(script.blocks[k], waitsAt(script.blocks[k], *thread)) : 0);
				}
			}
		}
	}
	std::printf("%d missions, %d could not be read\n", missions, bad);
	return bad == 0 && otherwise == 0 ? 0 : 1;
}
