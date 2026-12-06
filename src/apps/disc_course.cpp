#include "disc_course.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "formats/names.h"
#include "sim/action.h"
#include "sim/rules.h"

namespace socom {

namespace {

enum class Do { Nothing, Enter, Kill, KillOne, KillGroup, KillEnemies, Restrain, RestrainOne, Heal, HealSome, See, Hurt, Handle, HandleAll, Use, Set, Fight };

struct Step {
	Do what = Do::Nothing;
	std::uint32_t number = 0;      // of a region, or below kTasksBelow a task; of a task or objective; a hash
	std::string who;               // a person's name
	std::string after;             // the first objectives then: - is not asked, w waiting, a active, d done, f failed, ? whatever. Empty: not looked at
	int seconds = 8;               // until then at most. What must not change is waited for that long
};

struct Course {
	std::string_view level;
	std::vector<Step> steps;
};

// From the runs of the harness: the regions and nodes are those that it went to and used.
const std::vector<Course> &courses() {
	static const std::vector<Course> all{
		{"MOUNTAIN_SP/",
		 {{Do::Nothing, 0, "", "?a??aa?aw", 2},
		  {Do::Enter, 12, "", "?d??aa?aw"},
		  {Do::Kill, 18, "", "?d??da?aw"},
		  {Do::Handle, 2, "", "?d??dd?aw"},
		  {Do::Enter, 0x5E85EC0, "", "?d??dd?aw"},
		  {Do::KillGroup, 0, "gr_Pop_O01", "?d??dd?aw"},
		  {Do::KillGroup, 0, "gr_Pop_P01", "?d??dd?da", 20},
		  {Do::Enter, 11, "", "?d??dd?dd"}}},
		{"POPPY_FIELD_SP/",
		 {{Do::Nothing, 0, "", "aa????aa", 2},
		  {Do::Kill, 0, "", "da????aa"},
		  {Do::Kill, 1, "", "da????aa"},
		  {Do::Kill, 2, "", "dd????aa", 20},
		  {Do::Fight, 0, "", "dda???aa", 40},
		  {Do::Enter, 38, "", "ddd???aa"},
		  {Do::HandleAll, 6, "", "ddd???da"},
		  {Do::Handle, 5, "", "ddd???dd"},
		  {Do::Restrain, 5, "", "ddd?dddd", 20}}},
		{"HEROIN_COMPLEX_SP/",
		 {{Do::Nothing, 0, "", "aawaaw", 2},
		  {Do::Kill, 0, "", "adwaaw"},
		  {Do::Restrain, 4, "", "adwadw"},
		  {Do::Handle, 21, "", "adwddw"},
		  {Do::Handle, 1, "", "adwddw"},
		  {Do::Handle, 2, "", "adwddw"},
		  {Do::Handle, 3, "", "adwddw"},
		  {Do::Handle, 4, "", "adwddw"},
		  {Do::Handle, 5, "", "ddwddw"},
		  {Do::RestrainOne, 0, "gr_Host_A01_Dyn_0", "ddaddw"},
		  {Do::Enter, 0x3081180, "", "ddddda", 20},
		  {Do::Enter, 18, "", "dddddd"}}},
		{"VILLA_SP/",
		 {{Do::Set, 0xE1A4019C, "", ""},
		  {Do::Set, 0x6F2B067F, "", ""},
		  {Do::Fight, 0, "", "?awaaa", 2},
		  {Do::Handle, 7, "", "?awdaa", 20},
		  {Do::Enter, 8, "", "?awdad"},
		  {Do::Restrain, 4, "", "?aaddd", 60},
		  {Do::Handle, 0, "", "?adddd"},
		  {Do::Enter, 5, "", "?ddddd", 30}}},
		{"AIRPORT_SP/",
		 {{Do::Nothing, 0, "", "?aw??w", 2},
		  {Do::HandleAll, 1, "", "?da??w"},
		  {Do::Enter, 0x4883EC0, "", "?da??w"},
		  {Do::Use, 0xBEE943C9, "", "?da???"},  // the player is in the region still
		  {Do::Enter, 0x4883EC0, "", "?da??a", 20},
		  {Do::KillOne, 0xF08D495F, "", "?da??a"},
		  {Do::KillOne, 0x90917861, "", "?da??a"},
		  {Do::KillOne, 0xE79648F7, "", "?da??a"},
		  {Do::KillOne, 0x7E9F194D, "", "?da???"},
		  {Do::KillOne, 0x099829DB, "", "?da??d", 10},
		  {Do::Handle, 50, "", "?dd??d"}}},
		{"DAM_SP/",
		 {{Do::Nothing, 0, "", "?aaaaaaa", 2},
		  {Do::Fight, 0, "", "?aaaaaaa", 2},
		  {Do::Enter, 11, "", "?daaaaaa"},
		  {Do::Enter, 8, "", "?ddaaaaa"},
		  {Do::Handle, 1, "", "?dd?aaaa"},
		  {Do::Handle, 2, "", "?dd?aaaa"},
		  {Do::Handle, 3, "", "?ddfdaaa"},
		  {Do::HandleAll, 5, "", "?ddfddaa"},
		  {Do::Handle, 0, "", "?ddfddda", 90},
		  {Do::Nothing, 0, "", "?ddfddda", 60},
		  {Do::Enter, 15, "", "?ddfdddd"}}},
		{"VILLAGE_SP1/",
		 {{Do::Nothing, 0, "", "???a?waa", 2},
		  {Do::Enter, 0x6784C40, "", "???a?waa"},
		  // One of three houses is the rebels', which one differs: that one is to be gone to, in the others are two to fight.
		  {Do::Enter, 0x6C02B40, "", "???a?waa", 12},
		  {Do::Enter, 0x6503D00, "", "???a?waa", 12},
		  {Do::Enter, 0x8182C00, "", "???a?waa", 12},
		  {Do::KillEnemies, 0, "SlumHouse1", "???a?waa"},
		  {Do::KillEnemies, 0, "SlumHouse2", "???a?waa"},
		  {Do::KillEnemies, 0, "SlumHouse3", "???d?waa", 20},
		  {Do::Enter, 0x7101600, "", "???d?aaa", 25},
		  {Do::Kill, 8, "", "???d?aaa"},
		  {Do::Restrain, 5, "", "???d?daa"},
		  {Do::Enter, 0x7782400, "", "???d?daa", 12},
		  {Do::Enter, 0x7101600, "", "???d?daa"},
		  {Do::Enter, 0x6581C40, "", "???d?daa", 60},
		  {Do::Kill, 9, "", "???d?daa"},
		  {Do::Handle, 0, "", "???d?dda"},
		  {Do::Enter, 0x6784C40, "", "???d?dda", 2},
		  {Do::Use, 0xBB3C5285, "", "???d?ddd", 30}}},
		{"OLYMPIC_CAMP_SP/",
		 {{Do::Fight, 0, "", ""},
		  {Do::Nothing, 0, "", "wawwwwwf", 2},
		  {Do::Enter, 0x2681D80, "", "waaawwwf", 20},
		  {Do::Handle, 5, "", "waaawwwf"},
		  {Do::Handle, 6, "", "waaawwwf"},
		  {Do::Handle, 7, "", "wadawwwf"},
		  {Do::Enter, 0x1902680, "", "wadaawwf", 20},
		  {Do::Enter, 0x2E813C0, "", "wadaawwf", 39},
		  {Do::Heal, 0, "POW", "wadadwwf", 12},
		  {Do::Heal, 0, "gr_Host_A01_Dyn_0", "wadadwwf"},
		  {Do::RestrainOne, 0, "gr_Host_A01_Dyn_0", "wadadwwf"},
		  {Do::RestrainOne, 0, "gr_Host_B01_Dyn_0", "wadadwwf"},
		  {Do::RestrainOne, 0, "gr_Host_B02_Dyn_0", "wadadwwf"},
		  {Do::Heal, 0, "gr_Host_C01_Dyn_0", "wadadwwf"},
		  {Do::RestrainOne, 0, "gr_Host_C01_Dyn_0", "wadadwwf"},
		  {Do::Heal, 0, "gr_Host_C03_Dyn_0", "wadadwwf"},
		  {Do::RestrainOne, 0, "gr_Host_C03_Dyn_0", "wadadwwf"},
		  {Do::Heal, 0, "gr_Host_D01_Dyn_0", "wadadwwf"},
		  {Do::RestrainOne, 0, "gr_Host_D01_Dyn_0", "wadadwwf"},
		  {Do::Heal, 0, "gr_Host_D02_Dyn_0", "wadadwwf"},
		  {Do::RestrainOne, 0, "gr_Host_D02_Dyn_0", "wadadwwf"},
		  {Do::Heal, 0, "gr_Host_E03_Dyn_0", "wadadwwf"},
		  {Do::RestrainOne, 0, "gr_Host_E03_Dyn_0", "waddd??f"},
		  {Do::Handle, 3, "", "aaddd??f"},
		  {Do::Handle, 4, "", "daddd??f"},
		  {Do::Handle, 0, "", "daddd??f"},
		  {Do::Handle, 1, "", "daddd??f"},
		  {Do::Handle, 2, "", "ddddd??f"}}},
		{"WATER_RIG_SP/",
		 {{Do::Nothing, 0, "", "aw?????ww", 2},
		  {Do::Kill, 2, "", "aw?????ww"},
		  {Do::Kill, 3, "", "dw?????ww"},
		  {Do::Enter, 0x1982680, "", "da?????ww", 40},
		  {Do::Handle, 5, "", "da?????dw"},
		  {Do::Handle, 6, "", "da?????dd"},
		  {Do::Use, 0xEE68221F, "", "da????ddd", 40},
		  {Do::Handle, 4, "", "ddw???ddd", 15},
		  {Do::Enter, 0x3402480, "", "ddw???ddd", 15},
		  {Do::Enter, 0x15030C0, "", "ddw???ddd", 10},
		  {Do::Fight, 0, "", ""},
		  {Do::Nothing, 0, "", "ddw???ddd", 40},
		  {Do::Enter, 0x2702380, "", "ddw???ddd", 15},
		  {Do::Enter, 0x3402480, "", "dda???ddd", 40},
		  {Do::Kill, 8, "", "dda???ddd"},
		  {Do::Handle, 0, "", "dda???ddd"},
		  {Do::Handle, 1, "", "ddd???ddd"}}},
		{"VILLAGE_SP2/",
		 {{Do::Nothing, 0, "", "wwwawwwa", 2},
		  {Do::Fight, 0, "", ""},
		  {Do::HealSome, 4, "helpme", "wwwawwwa"},
		  {Do::HealSome, 1, "helpme", "ww?dwwwa", 20},
		  {Do::Handle, 2, "", "ww?ddwwa"},
		  {Do::Enter, 0x60815C0, "", "????dwww", 40},
		  {Do::KillOne, 0, "Guards_Dyn_0", "????dwww"},
		  {Do::KillOne, 0, "Guards_Dyn_1", "????dwww"},
		  {Do::KillOne, 0, "Guards_Dyn_2", "????dwww"},
		  {Do::See, 0, "NIGHTOWL_Dyn_0", "dd?dd?ww", 12},
		  {Do::RestrainOne, 0, "Churchy1_Dyn_0", "dd?ddaw?"},
		  {Do::RestrainOne, 0, "Churchy1_Dyn_1", "dd?ddaw?"},
		  {Do::RestrainOne, 0, "Churchy2_Dyn_0", "dd?dddw?", 20},
		  {Do::Nothing, 0, "", "dd?ddda?", 40},
		  {Do::Enter, 0x5882C80, "", "dd?ddda?", 5},
		  {Do::Fight, 0, "", "dd?dddd?", 120}}},
		{"FORT_SP/",
		 {{Do::Nothing, 0, "", "aaaawwwwwa", 2},
		  {Do::Enter, 15, "", "daaawwwwwa"},
		  {Do::Kill, 17, "", "daadwwwwwa"},
		  {Do::Handle, 1, "", "daadwwwwwa"},
		  {Do::Handle, 2, "", "daadwwwwwa"},
		  {Do::Handle, 3, "", "daadwwwwwa"},
		  {Do::Handle, 4, "", "dadd?wwwwa"},
		  {Do::Handle, 0, "", "dddd?wwwwa"},
		  {Do::Handle, 19, "", "ddddawwwwd", 60},
		  {Do::Enter, 18, "", "ddddd????d", 30}}},
		{"SOVIET_BASE_SP/",
		 {{Do::Nothing, 0, "", "aawwwawww", 2},
		  {Do::Kill, 0, "", "dawwwawww"},
		  {Do::Kill, 1, "", "dawwwawww"},
		  {Do::Handle, 28, "", "ddaaaawaw", 20},
		  {Do::Restrain, 7, "", "ddaaaawdw"},
		  {Do::Kill, 2, "", "ddaaaawdw"},
		  {Do::Kill, 3, "", "ddaaaawdw"},
		  {Do::Kill, 4, "", "ddadaawdw"},
		  {Do::Enter, 27, "", "ddddaawdw"},
		  {Do::Handle, 7, "", "ddddaawda"},
		  {Do::Handle, 8, "", "ddddaawdd"},
		  {Do::Handle, 5, "", "dddd?dwdd"}}},
		{"BORDER_TOWN_SP/",
		 {{Do::Nothing, 0, "", "wwwwwwwwa", 2},
		  {Do::Fight, 0, "", ""},
		  {Do::RestrainOne, 0, "citizen", "?wwaawaad"},
		  {Do::Enter, 0x3D82940, "", "?waaawaad", 20},
		  {Do::Heal, 0, "Civ1", "?waaawaad"},
		  {Do::RestrainOne, 0, "Civ1", "?waaawaad"},
		  {Do::Heal, 0, "Civ2", "?waaawaad"},
		  {Do::RestrainOne, 0, "Civ2", "?waaawaad"},
		  {Do::Heal, 0, "Civ3", "?waaawaad"},
		  {Do::RestrainOne, 0, "Civ3", "?wdaawaad"},
		  {Do::Enter, 0x5F82B00, "", "??daawadd"},
		  {Do::Restrain, 4, "", "??dadwadd"},
		  {Do::Handle, 0, "", "??dadwadd"},
		  {Do::Handle, 1, "", "??dadwadd"},
		  {Do::Handle, 2, "", "??dadwadd"},
		  {Do::Handle, 3, "", "??dddwadd"},
		  {Do::HandleAll, 6, "", "??ddd?ddd"},
		  {Do::Nothing, 0, "", "??dddaddd", 30},
		  {Do::Handle, 25, "", "??ddddddd", 20}}},
		{"RIVERBED_SP/",
		 {{Do::Nothing, 0, "", "aawwwww", 2},
		  {Do::Kill, 0, "", "aawwwww"},
		  {Do::Kill, 1, "", "aawwwww"},
		  {Do::Kill, 2, "", "aawwwww"},
		  {Do::Kill, 3, "", "adwwwww"},
		  {Do::Enter, 0x6986680, "", "adawwww", 20},
		  {Do::Nothing, 0, "", "adawwww", 10},
		  {Do::Enter, 0x7507700, "", "adaawww", 60},
		  {Do::Handle, 10, "", "adaadww"},
		  {Do::Handle, 9, "", "adaaddw"},
		  {Do::Handle, 6, "", "adaaddw"},
		  {Do::Handle, 7, "", "adaaddw"},
		  {Do::Handle, 8, "", "addaddw"},
		  {Do::Handle, 4, "", "addaddw"},
		  {Do::Handle, 5, "", "addddd?"},
		  {Do::Hurt, 0, "condor", "addddd?", 20},
		  {Do::RestrainOne, 0, "condor", "dddddd?", 20}}},
	};
	return all;
}

constexpr std::uint32_t kTasksBelow = 10000;

// Who is sent somewhere is there at once, and those on ordered routes walk them: nobody thinks here.
void arrive(const sim::Ground &ground, const std::vector<formats::Regions::Route> &routes, sim::State &state) {
	for (sim::Person &person : state.people) {
		sim::Mind &mind = person.mind;
		if (mind.bid == sim::Bid::None && mind.bidSpeed > 0 && mind.route < routes.size() && mind.point < routes[mind.route].points.size() && person.health > 0 && !mind.back) {
			// Along an ordered route, straight from point to point.
			const auto &to = routes[mind.route].points[mind.point];
			const float x = to[0] - person.position[0], z = to[1] - person.position[2], left = std::hypot(x, z), far = mind.bidSpeed * sim::rules::kStep;
			const float part = left <= far ? 1 : far / left;
			person.position[0] += x * part;
			person.position[2] += z * part;
			if (left <= far) {
				mind.back = mind.point + 1 == routes[mind.route].points.size();
				mind.point += mind.back ? 0 : 1;
			}
		}
		if (person.mind.bid == sim::Bid::Going && person.health > 0) {
			const auto support = ground.support(person.mind.bidTo[0], person.mind.bidTo[1], person.position[1] + sim::rules::kClimb);
			person.position = {person.mind.bidTo[0], support ? support->feet : person.position[1], person.mind.bidTo[1]};
			person.mind.bid = sim::Bid::Arrived;
		}
	}
}

// One course at a time.
class Walk {
public:
	Walk(const sim::Story &story, const sim::Rules &rules, const sim::Ground &ground, sim::State &state, sim::Skipped &skipped) : story_(story), rules_(rules), ground_(ground), state_(state), skipped_(skipped) {}

	// Whether it could be done at all.
	bool take(const Step &step) {
		const auto who = std::ranges::find(state_.people, step.who.empty() ? step.number : formats::nameHash(step.who), &sim::Person::name);
		const bool there = who != state_.people.end();
		switch (step.what) {
		case Do::Nothing: return true;
		case Do::Enter: return enter(step.number);
		case Do::Kill:
			for (sim::Person &person : state_.people) {
				person.health = ofTask(step.number, person) ? 0 : person.health;
			}
			return step.number < story_.mission.tasks.size();
		case Do::Restrain:
			for (sim::Person &person : state_.people) {
				// Whom of them this run has differs. One at a time: those of one step are counted as one.
				const bool before = person.restrained;
				person.restrained = person.restrained || (step.number < story_.mission.objectives.size() && std::ranges::any_of(story_.mission.objectives[step.number].sets, [&](const std::vector<std::size_t> &set) {
					return std::ranges::any_of(set, [&](std::size_t task) { return story_.mission.tasks[task].group == person.group; });
				}));
				wait(person.restrained != before ? 2 : 0);
			}
			return step.number < story_.mission.objectives.size();
		case Do::KillOne:
			// Not all are in every run.
			if (there) {
				who->health = 0;
			}
			return there || step.who.empty();
		case Do::KillEnemies:
			for (sim::Person &person : state_.people) {
				const bool one = person.group < story_.mission.groups.size() && story_.mission.groups[person.group].name == step.who;
				person.health = one && (person.side & (sim::kFriend | sim::kEnemy)) == sim::kEnemy ? 0 : person.health;
			}
			return true;
		case Do::KillGroup:
			for (sim::Person &person : state_.people) {
				const bool one = person.group < story_.mission.groups.size() && story_.mission.groups[person.group].name == step.who;
				person.health = one ? 0 : person.health;
			}
			return true;
		case Do::RestrainOne: return there && ((who->restrained = true), true);
		case Do::Heal:
			if (there) {
				sim::heal(state_, static_cast<std::size_t>(who - state_.people.begin()));
			}
			return there;
		case Do::HealSome: {
			std::uint32_t left = step.number;
			for (std::size_t i = 0; i < state_.people.size(); ++i) {
				const sim::Person &person = state_.people[i];
				const bool one = person.group < story_.mission.groups.size() && story_.mission.groups[person.group].name.contains(step.who);
				if (one && person.health <= 0 && left > 0) {
					sim::heal(state_, i);
					--left;
				}
			}
			return left == 0;
		}
		case Do::Hurt: return there && ((who->health = 0.9f), (who->asleep = false), true);
		case Do::See: return there && see(*who);
		case Do::Handle: return handle(step.number);
		case Do::HandleAll:
			for (const std::vector<std::size_t> &set : step.number < story_.mission.objectives.size() ? story_.mission.objectives[step.number].sets : std::vector<std::vector<std::size_t>>{}) {
				for (const std::size_t task : set) {
					if (state_.scripts.variables.contains(story_.mission.tasks[task].variable)) {
						(void)handle(static_cast<std::uint32_t>(task));
					}
				}
			}
			return true;
		case Do::Set:
			state_.scripts.set(step.number, 2);
			return true;
		case Do::Use: return use(step.number);
		case Do::Fight:
			for (sim::Person &person : state_.people) {
				const bool task = std::ranges::any_of(story_.mission.tasks, [&](const formats::Mission::Task &one) {
					return ((one.kind == 2 || one.kind == 3) && one.group == person.group) || (one.kind == 11 && std::ranges::any_of(one.areas, [&](std::size_t area) { return std::ranges::contains(story_.mission.areas[area].groups, person.group); }));
				});
				const bool guard = person.group < story_.mission.groups.size() && story_.mission.groups[person.group].name == "Guards";
				if (!task && !guard && (person.side & (sim::kFriend | sim::kEnemy)) == sim::kEnemy && person.group != sim::kNoGroup) {
					person.health = 0;
				}
			}
			return true;
		}
		return false;
	}

	void wait(int steps) {
		for (int i = 0; i < steps; ++i) {
			sim::skipScene(story_, state_);
			sim::step(story_, rules_, state_, skipped_, &ground_);
			arrive(ground_, story_.regions.routes, state_);
		}
	}

	std::string standings() const {
		std::string out;
		for (std::size_t i = 0; i < story_.mission.objectives.size(); ++i) {
			out += "wadf"[static_cast<std::size_t>(sim::standing(story_, state_, i))];
		}
		return out;
	}

private:
	bool ofTask(std::uint32_t number, const sim::Person &person) const {
		return number < story_.mission.tasks.size() && std::ranges::any_of(story_.mission.tasks[number].areas, [&](std::size_t area) { return std::ranges::contains(story_.mission.areas[area].groups, person.group); });
	}

	bool enter(std::uint32_t number) {
		if (number < kTasksBelow) {
			if (number >= story_.mission.tasks.size() || story_.mission.tasks[number].regions.empty()) {
				return false;
			}
			number = story_.mission.tasks[number].regions.front();
		}
		const auto *region = sim::regionOf(story_, number);
		if (region == nullptr || region->map >= story_.regions.maps.size()) {
			return false;
		}
		const auto &map = story_.regions.maps[region->map];
		const auto middle = [&](std::size_t axis, std::size_t i) {
			return map.low[axis] + (static_cast<float>(region->first[i]) + static_cast<float>(region->across[i]) / 2) * formats::Regions::kCell;
		};
		const auto support = ground_.support(middle(0, 0), middle(2, 1), map.high[1]);
		state_.player.position = {middle(0, 0), support ? support->feet : map.low[1], middle(2, 1)};
		return true;
	}

	bool see(const sim::Person &person) {
		constexpr int kTurns = 24;
		for (int k = 0; k < kTurns; ++k) {
			const float angle = 2 * sim::rules::kHalfTurn * static_cast<float>(k) / kTurns, x = person.position[0] - 25 * std::sin(angle), z = person.position[2] - 25 * std::cos(angle);
			const auto support = ground_.support(x, z, person.position[1] + 5);
			const sim::Vector head{x, person.position[1] + 15, z}, chest{person.position[0], person.position[1] + sim::rules::kChest, person.position[2]};
			if (support && std::abs(support->feet - person.position[1]) < 8 && ground_.open(head, chest) >= 1) {
				state_.player.position = {x, support->feet, z};
				state_.player.yaw = angle;
				return true;
			}
		}
		return false;
	}

	// As when what a task is about has been taken, photographed, blown up or used.
	bool handle(std::uint32_t number) {
		if (number >= story_.mission.tasks.size() || !sim::possible(story_, state_, number)) {
			return false;
		}
		const std::uint32_t node = story_.mission.tasks[number].node;
		const bool used = story_.mission.tasks[number].kind == 7 && use(node);
		if (!used) {
			state_.handled.push_back(number);
			for (const formats::Usable &one : story_.usables) {
				if (one.node == node) {
					state_.scripts.set(one.variable, 1);
				}
			}
		}
		return true;
	}

	bool use(std::uint32_t node) {
		for (std::size_t i = 0; i < story_.usables.size(); ++i) {
			if (story_.usables[i].node == node) {
				sim::use(story_, state_, i);
				return true;
			}
		}
		return false;
	}

	const sim::Story &story_;
	const sim::Rules &rules_;
	const sim::Ground &ground_;
	sim::State &state_;
	sim::Skipped &skipped_;
};

bool matches(std::string_view wanted, std::string_view is) {
	for (std::size_t i = 0; i < wanted.size(); ++i) {
		if (wanted[i] != '?' && (i >= is.size() || is[i] != wanted[i])) {
			return false;
		}
	}
	return true;
}

const Course *courseOf(std::string_view file) {
	const auto found = std::ranges::find_if(courses(), [&](const Course &one) { return file.contains(one.level); });
	return found == courses().end() ? nullptr : &*found;
}

}  // namespace

bool hasCourse(std::string_view file) { return courseOf(file) != nullptr; }

int takeCourse(std::string_view file, const sim::Story &story, const sim::Rules &rules, const sim::Ground &ground, sim::State &state, sim::Skipped &skipped) {
	constexpr int kSecond = 60;
	const Course *course = courseOf(file);
	if (course == nullptr) {
		return 0;
	}
	Walk walk(story, rules, ground, state, skipped);
	int bad = 0;
	std::string before = walk.standings();
	for (std::size_t i = 0; i < course->steps.size(); ++i) {
		const Step &step = course->steps[i];
		const bool done = walk.take(step);
		// What is to be as it was has to stay so.
		const bool stays = matches(step.after, before);
		bool right = done && step.after.empty();
		for (int at = 0; at < step.seconds * kSecond && !step.after.empty() && !(right && !stays); ++at) {
			walk.wait(1);
			right = done && matches(step.after, walk.standings());
			if (stays && !right && done) {
				break;
			}
		}
		// Others that change with it, as scripts of what is done, come a little later.
		walk.wait(kSecond);
		const std::string now = walk.standings();
		if (!right) {
			++bad;
			std::printf("  step %zu: %s%s, in the game %s\n", i, done ? "" : "could not be done; ", now.c_str(), step.after.c_str());
		}
		before = now;
	}
	const bool over = sim::over(state) || [&] {
		walk.wait(60 * kSecond);
		return sim::over(state);
	}();
	if (!over) {
		++bad;
		std::printf("  it does not end: %s\n", walk.standings().c_str());
	}
	std::printf("  %zu steps, %d otherwise; %u of command equity, %d of influence\n", course->steps.size(), bad, sim::earned(state).value_or(0), sim::influenceEarned(state));
	return bad;
}

int takeDynamic(const sim::Story &story, const sim::Rules &rules, const sim::Ground &ground, sim::State &state) {
	constexpr int kSecond = 60, kWait = 40;
	sim::Skipped skipped;
	// Who is of which group is known then.
	sim::begin(story, state);
	Walk walk(story, rules, ground, state, skipped);
	walk.wait(2 * kSecond);
	const auto wayOut = static_cast<std::size_t>(std::ranges::find_if(story.mission.objectives, &formats::Mission::Objective::last) - story.mission.objectives.begin());
	const std::string before = walk.standings();
	std::string wrong;
	if (wayOut >= story.mission.objectives.size() || before[wayOut] != 'w') {
		wrong += "; no way out, or it is open";
	}
	std::size_t primaries = 0;
	for (std::size_t i = 0; i < wayOut && wayOut < story.mission.objectives.size(); ++i) {
		const formats::Mission::Objective &objective = story.mission.objectives[i];
		if (!objective.primary) {
			continue;
		}
		++primaries;
		if (walk.standings()[i] != 'a' || walk.standings()[wayOut] != 'w') {
			wrong += "; " + std::to_string(i) + " is not to be done, or the way out is open";
		}
		std::size_t done = 0;
		for (const std::vector<std::size_t> &set : objective.sets) {
			for (const std::size_t task : set) {
				const formats::Mission::Task &one = story.mission.tasks[task];
				const auto number = static_cast<std::uint32_t>(task);
				bool could = false;
				for (sim::Person &person : state.people) {
					if (one.kind <= 3 && person.group == one.group && one.kind != 0) {
						person.health = one.kind == 1 ? 0 : person.health;
						person.restrained = one.kind != 1;
						could = true;
					}
				}
				if (one.kind == 11) {
					could = walk.take({Do::Kill, number, "", ""});
				} else if (one.kind >= 5 && one.kind <= 8) {
					could = walk.take({Do::Handle, number, "", ""});
					// One after another: they have one script, which takes its time.
					for (int k = 0; k < kWait * kSecond && sim::value(state, one.variable) == 0; ++k) {
						walk.wait(1);
					}
				}
				done += could ? 1 : 0;
				if (!could) {
					wrong += "; task " + std::to_string(task) + " of kind " + std::to_string(one.kind) + " cannot be done";
				}
			}
		}
		for (int k = 0; k < kWait * kSecond && walk.standings()[i] != 'd'; ++k) {
			walk.wait(1);
		}
		if (done == 0 || walk.standings()[i] != 'd') {
			wrong += "; " + std::to_string(i) + " is not done";
		}
	}
	walk.wait(2);
	// Or done, where the player began there.
	if (wrong.empty() && walk.standings()[wayOut] == 'w') {
		wrong += "; the way out does not open";
	}
	if (wrong.empty()) {
		(void)walk.take({Do::Enter, static_cast<std::uint32_t>(story.mission.objectives[wayOut].sets.front().front()), "", ""});
		walk.wait(kWait * kSecond);
		if (!sim::over(state)) {
			wrong += "; it does not end: " + walk.standings();
		}
	}
	if (primaries < 1 || primaries > 2) {
		wrong += "; " + std::to_string(primaries) + " primary";
	}
	std::printf("  %s%s\n", before.c_str(), wrong.empty() ? " ends" : wrong.c_str());
	return wrong.empty() ? 0 : 1;
}

}  // namespace socom
