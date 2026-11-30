// Runs the scripts of the missions of a disc, with a player who stays where the mission starts. With a level: what they come to. With
// "play": does what each objective asks for, as tools/harness/watch_gameplay_mission.py does in the game, until the mission is over. With
// "hands": stands by everything that is done by hand and does it with the buttons.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <set>
#include <string_view>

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

bool goTo(const sim::Story &story, const sim::Ground &ground, sim::State &state, std::uint32_t number) {
	const auto *region = sim::regionOf(story, number);
	if (region == nullptr || region->map >= story.regions.maps.size()) {
		return false;
	}
	const auto &map = story.regions.maps[region->map];
	const auto middle = [&](std::size_t axis, std::size_t i) {
		return map.low[axis] + (static_cast<float>(region->first[i]) + static_cast<float>(region->across[i]) / 2) * formats::Regions::kCell;
	};
	const auto support = ground.support(middle(0, 0), middle(2, 1), map.high[1]);
	state.player.position = {middle(0, 0), support ? support->feet : map.low[1], middle(2, 1)};
	return true;
}

// Does what a script waits for, as far as that is about people and places. Whether there was anything to do.
bool satisfy(const sim::Story &story, const sim::Ground &ground, sim::State &state, const formats::Script &script) {
	bool some = false;
	const auto operand = [](const formats::Command &command, std::size_t i) { return i < command.operands.size() ? command.operands[i] : 0u; };
	for (const formats::Block &block : script.blocks) {
		for (const formats::Command &command : block.commands) {
			const bool waits = command.is(formats::Op::WaitUntil) || command.is(formats::Op::While);
			for (const formats::Command &condition : waits ? command.conditions : std::vector<formats::Command>{}) {
				constexpr std::uint32_t kEqual = 2, kHealth = 2, kRestrained = 0x16, kSurrendered = 6;
				const auto who = [&](std::size_t at) {
					const std::uint32_t symbol = operand(condition, at) >> 16;
					return symbol < script.symbols.size() ? std::ranges::find(state.people, script.symbols[symbol], &sim::Person::name) : state.people.end();
				};
				if (condition.is(formats::Op::InRegion)) {
					const std::uint32_t symbol = operand(condition, 5) >> 16;
					const bool player = symbol < script.symbols.size() && script.symbols[symbol] == formats::nameHash("player");
					some |= player && goTo(story, ground, state, operand(condition, 3));
				} else if (condition.is(formats::Op::InView) && (operand(condition, 3) >> 16) < script.symbols.size() && script.symbols[operand(condition, 3) >> 16] == formats::nameHash("player")) {
					// Beside them, at whichever side they are seen from.
					const auto person = who(5);
					for (int k = 0; person != state.people.end() && k < 24 && !some; ++k) {
						const float angle = 2 * sim::rules::kHalfTurn * static_cast<float>(k) / 24, x = person->position[0] - 25 * std::sin(angle), z = person->position[2] - 25 * std::cos(angle);
						const auto support = ground.support(x, z, person->position[1] + 5);
						const sim::Vector head{x, person->position[1] + 15, z}, chest{person->position[0], person->position[1] + sim::rules::kChest, person->position[2]};
						if (support && std::abs(support->feet - person->position[1]) < 8 && ground.open(head, chest) >= 1) {
							state.player.position = {x, support->feet, z};
							state.player.yaw = angle;
							some = true;
						}
					}
				} else if (condition.is(formats::Op::InState) && operand(condition, 1) == kSurrendered) {
					// Who is hurt may, and what is waited for after that is not for now.
					if (const auto person = who(2); person != state.people.end() && person->health == 1 && !person->surrendered) {
						person->asleep = false;
						person->health = 0.9f;
						return true;
					}
				} else if (condition.is(formats::Op::InState) && operand(condition, 1) == kRestrained) {
					if (const auto person = who(2); person != state.people.end() && !person->restrained) {
						person->restrained = some = true;
					}
				} else if (condition.is(formats::Op::Parameter) && operand(condition, 1) == (kEqual << 16 | kHealth) && operand(condition, 2) == 0) {
					if (const auto person = who(3); person != state.people.end() && person->health > 0) {
						person->health = 0;
						some = true;
					}
				}
			}
		}
	}
	return some;
}

// The same for the running scripts that set a variable that a task has or its script waits for.
bool satisfyOthers(const sim::Story &story, const sim::Ground &ground, sim::State &state, const formats::Script *waiting, std::uint32_t variable) {
	const auto named = [](const formats::Script &script, const formats::Command &command) { return command.is(formats::Op::Valve) && !command.operands.empty() && command.operands[0] < script.symbols.size() ? script.symbols[command.operands[0]] : 0u; };
	std::set<std::uint32_t> variables{variable};
	for (const formats::Block &block : waiting != nullptr ? waiting->blocks : std::vector<formats::Block>{}) {
		for (const formats::Command &command : block.commands) {
			for (const formats::Command &condition : command.is(formats::Op::WaitUntil) ? command.conditions : std::vector<formats::Command>{}) {
				variables.insert(named(*waiting, condition));
			}
		}
	}
	variables.erase(0);
	bool some = false;
	for (const formats::Script &script : story.program.scripts) {
		const auto number = static_cast<std::size_t>(&script - story.program.scripts.data());
		const bool runs = std::ranges::contains(state.scripts.threads, number, &script::Thread::script);
		const bool sets = runs && &script != waiting && std::ranges::any_of(script.blocks, [&](const formats::Block &block) {
			return std::ranges::any_of(block.commands, [&](const formats::Command &command) { return variables.contains(named(script, command)); });
		});
		some = (sets && satisfy(story, ground, state, script)) || some;
	}
	return some;
}

// Whether there was anything to do for a task.
bool fulfil(const sim::Story &story, const sim::Ground &ground, sim::State &state, const Mission::Task &task) {
	if (task.variable != 0 && (!state.scripts.variables.contains(task.variable) || sim::value(state, task.variable) == 1)) {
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
			if (goTo(story, ground, state, number)) {
				return true;
			}
		}
		return false;
	case 0: {
		// What its script waits for.
		const auto script = std::ranges::find(story.program.scripts, task.script, &formats::Script::name);
		const formats::Script *own = script != story.program.scripts.end() ? &*script : nullptr;
		return (own != nullptr && satisfy(story, ground, state, *own)) || satisfyOthers(story, ground, state, own, task.variable);
	}
	default:
		// With hands, where it can be.
		if (!sim::possible(story, state, static_cast<std::size_t>(&task - story.mission.tasks.data()))) {
			return false;
		}
		state.scripts.set(task.variable, 1);
		return true;
	}
}

void playThrough(const sim::Story &story, const sim::Ground &ground, sim::State &state, sim::Skipped &skipped) {
	const auto wait = [&](int seconds) {
		for (int i = 0; i < 60 * seconds; ++i) {
			sim::step(story, state, skipped, &ground);
		}
	};
	wait(2);
	bool sweptInVain = false;
	std::set<std::size_t> used;
	std::set<std::pair<std::uint32_t, std::uint32_t>> seen;
	std::size_t next = 0;
	for (int round = 0; round < 120 && !sim::over(state); ++round) {
		bool did = false;
		for (std::size_t i = 0; i < story.mission.objectives.size() && !did; ++i) {
			const Mission::Objective &objective = story.mission.objectives[i];
			if (sim::standing(story, state, i) != sim::Standing::Active || !objective.primary) {
				continue;
			}
			for (const auto &set : objective.sets) {
				for (const std::size_t task : set) {
					did = did || fulfil(story, ground, state, story.mission.tasks[task]);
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
		// Then what can be used, one after another, and where regions are that scripts wait in.
		for (std::size_t i = 0; i < story.usables.size() && !did; ++i) {
			const formats::Usable &one = story.usables[i];
			const bool task = std::ranges::find(story.mission.tasks, one.node, &Mission::Task::node) != story.mission.tasks.end();
			if (!task && !used.contains(i) && (one.how == 0 || one.how == 2) && story.places.contains(one.node) && sim::value(state, one.variable) == 0) {
				sim::use(story, state, i);
				used.insert(i);
				std::printf(" used");
				did = true;
			}
		}
		if (did) {
			wait(5);
			continue;
		}
		// Who is left to be fought, before going anywhere: leaving a place can fail what was to be done there.
		for (sim::Person &person : state.people) {
			const bool single = std::ranges::any_of(story.mission.tasks, [&](const Mission::Task &task) { return (task.kind == 2 || task.kind == 3) && task.group == person.group; });
			if (!single && person.health > 0 && !person.restrained && (person.side & (sim::kFriend | sim::kEnemy)) == sim::kEnemy) {
				person.health = 0;
				did = true;
			}
		}
		if (did) {
			std::printf(" fought");
			wait(90);
			continue;
		}
		// On from region to region until a variable has a value that it has not had, and around once at most in vain.
		const auto fresh = [&] {
			bool some = false;
			for (const auto &one : state.scripts.variables) {
				some = seen.insert(one).second || some;
			}
			return some;
		};
		(void)fresh();
		bool any = false;
		const std::size_t regions = story.regions.regions.size();
		for (std::size_t i = 0; i < regions && !any && !sweptInVain && !sim::over(state); ++i, ++next) {
			Mission::Task there;
			there.kind = 12;
			there.regions = {story.regions.regions[next % regions].number};
			const auto lost = [&] {
				std::size_t out = 0;
				for (std::size_t k = 0; k < story.mission.objectives.size(); ++k) {
					out += sim::standing(story, state, k) == sim::Standing::Failed ? 1u : 0u;
				}
				return out;
			};
			// Some are only there to fail who goes there.
			const sim::State back = state;
			const std::size_t failed = lost();
			if (fulfil(story, ground, state, there)) {
				wait(4);
				if (lost() > failed) {
					state = back;
				} else {
					any = fresh();
				}
			}
		}
		sweptInVain = !any;
		if (any) {
			std::printf(" went");
		}
		wait(any ? 60 : 12);
	}
	const std::set<std::uint32_t> unseen = sim::unseen(story, state);
	std::printf(" %s; of %zu nodes %zu switched, %zu unseen\n", sim::over(state) ? "OVER" : "not over", story.nodes.size(), state.switched.size(), unseen.size());
}

// Whether a task is done by the buttons alone, from some place around it where the player can stand.
bool withHands(const sim::Story &story, const sim::Ground &ground, const sim::State &from, std::size_t number) {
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
					sim::step(ground, state, input);
					sim::act(ground, story, state, input);
					sim::step(story, state, skipped, &ground);
				}
			};
			sim::Input press;
			(photo ? press.circle : press.reload) = true;
			go(press, 5);
			go({}, task.kind == 8 ? 600 : 200);
			if (sim::value(state, task.variable) == 1) {
				return true;
			}
		}
	}
	return false;
}

// All that can ever be done, whether or not it can yet.
void handsOn(const sim::Story &story, const sim::Ground &ground, sim::State from) {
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
		const bool done = withHands(story, ground, from, i);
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
	const bool play = argc == 3 && std::string_view(argv[2]) == "play";
	const bool hands = argc == 3 && std::string_view(argv[2]) == "hands";
	if (argc != 2 && argc != 4 && !play && !hands) {
		std::fprintf(stderr, "usage: disc_story IMAGE [play | hands | LEVEL SECONDS]\n  With a level it prints the variables and where the scripts are after so many seconds.\n");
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
		story.usables = sim::meaningful(story.mission, story.program, std::move(*usables));
		sim::State state;
		if (*start) {
			state = sim::start(ground, (*start)->position, (*start)->heading);
		}
		state.people = sim::populate(story.mission, story.regions, ground, 1);
		// The teammate, about whom scripts ask. Where they stand does not matter here.
		sim::Person mate{formats::nameHash("able2"), 0, state.player.position, 0};
		mate.side = sim::kMateSide;
		mate.asleep = false;
		state.people.insert(state.people.begin(), mate);
		sim::begin(story, state);
		sim::Skipped skipped;
		if (hands) {
			for (int i = 0; i < 120; ++i) {
				sim::step(story, state, skipped, &ground);
			}
			std::printf("%s:", file.c_str());
			handsOn(story, ground, state);
			continue;
		}
		if (play) {
			std::printf("%s:", file.c_str());
			playThrough(story, ground, state, skipped);
		}
		for (double at = 0; at < seconds && !play; at += static_cast<double>(sim::rules::kStep)) {
			sim::step(story, state, skipped, &ground);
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
	return bad == 0 ? 0 : 1;
}
