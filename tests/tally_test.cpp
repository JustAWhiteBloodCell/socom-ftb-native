#include <cstdio>
#include <string>

#include "sim/ai.h"
#include "sim/ground.h"
#include "sim/tally.h"

using namespace socom;
using namespace socom::sim;

namespace {

int failures = 0;

void check(bool ok, const std::string &what) {
	if (!ok) {
		std::fprintf(stderr, "FAILED: %s\n", what.c_str());
		++failures;
	}
}

State three() {
	State state;
	state.people.resize(3);
	for (Person &person : state.people) {
		person.health = 1;
		person.parts.fill(1);
	}
	return state;
}

void testShots() {
	State state = three();
	auto before = alive(state);
	state.shots = {{{}, {}, kNobody, kThePlayer}, {{}, {}, 1, kThePlayer}, {{}, {}, 2, 0}};
	count(state, before);
	check(state.tally == Tally{2, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}, "the player's shots and hits, not another's");
	// Who is no enemy, hit.
	State innocent = three();
	innocent.people[1].side = 0;
	innocent.shots = {{{}, {}, 1, kThePlayer}, {{}, {}, 0, kThePlayer}};
	count(innocent, alive(innocent));
	check(innocent.tally.innocentHits == 1 && innocent.tally.hits == 2, "a hit on who is no enemy");
	// The teammate's, when it is known who that is.
	State side = three();
	const auto living = alive(side);
	side.people[0].health = 0;
	side.people[0].parts[kHead] = 0;
	side.shots = {{{}, {}, 0, 2}, {{}, {}, kNobody, 2}};
	count(side, living, 2);
	check(side.tally.mateShots == 2 && side.tally.mateHeadShots == 1 && side.tally.shots == 0 && side.tally.kills == 0, "the teammate's shots and kills through the head, apart");
	// A kill through the head of one who had not noticed.
	before = alive(state);
	state.people[0].health = 0;
	state.people[0].parts[kHead] = 0;
	state.shots = {{{}, {}, 0, kThePlayer}};
	count(state, before);
	check(state.tally.kills == 1 && state.tally.headShots == 1 && state.tally.stealthKills == 1, "a kill, by the head, unseen");
	// The body of one who was alarmed, and one who was dead already.
	before = alive(state);
	state.people[1].health = 0;
	state.people[1].mind.alarmed = true;
	state.shots = {{{}, {}, 1, kThePlayer}, {{}, {}, 0, kThePlayer}};
	count(state, before);
	check(state.tally.kills == 2 && state.tally.headShots == 1 && state.tally.stealthKills == 1 && state.tally.hits == 4, "neither by the head nor unseen; the dead are hit and not killed again");
	check(state.tally.torsoKills == 0, "one with limbs left is no kill through the torso");
	// Through the torso, which takes every limb with it, and through a limb, which leaves the others.
	State body = three();
	before = alive(body);
	body.people[0].health = 0;
	body.people[0].parts = {1, 0, 0, 0, 0, 0};
	body.people[1].health = 0;
	body.people[1].parts = {1, 0, 1, 0, 1, 1};
	body.people[2].health = 0;
	body.people[2].parts = {1, 0, 0, 0, 0, 0};
	body.shots = {{{}, {}, 0, kThePlayer}, {{}, {}, 1, kThePlayer}, {{}, {}, 2, 1}};
	count(body, before, 1);
	check(body.tally.torsoKills == 1 && body.tally.headShots == 0 && body.tally.kills == 2 && body.tally.mateTorsoKills == 1, "kills through the torso, the player's and the teammate's");
	state.tally.shots = 65535;
	state.shots = {{{}, {}, kNobody, kThePlayer}};
	count(state, alive(state));
	check(state.tally.shots == 65535, "16 bits, as the game keeps them");
}

void testObjectives() {
	Story story;
	const auto add = [&](std::uint32_t variable, bool primary, bool bonus) {
		formats::Mission::Objective one;
		one.variable = variable;
		one.primary = primary;
		one.bonus = bonus;
		story.mission.objectives.push_back(one);
	};
	add(10, true, false);
	add(11, true, false);
	add(12, false, false);
	add(13, false, true);
	add(0, false, false);  // not in this run
	State state;
	state.scripts.set(10, 1);
	state.scripts.set(11, 2);
	state.scripts.set(13, 1);
	check(objectivesGrade(story, state) == 70, "done and failed primary ones, no secondary one, and a bonus one that does not count");
	state.scripts.set(12, 1);
	check(objectivesGrade(story, state) == 93, "and the secondary one");
	// One that does not count yet is left out.
	story.mission.objectives[2].active = 14;
	state.scripts.set(12, 0);
	check(objectivesGrade(story, state) == 93, "a secondary one that is not active is not there");
	// Of a made-up mission the bonus ones count, and with all done it is whole.
	story.mission.madeUp = true;
	check(objectivesGrade(story, state) == 100, "a made-up mission's bonus one");
	state.scripts.set(13, 0);
	check(objectivesGrade(story, state) == 93, "and not done");
}

void testCommands() {
	State state;
	Person mate;
	mate.name = 7;
	mate.health = 1;
	state.people = {mate};
	const Ground ground(std::vector<formats::CollisionPolygon>{});
	tell(ground, state, 7, Order::HoldFire);
	tell(ground, state, 7, Order::Follow);
	check(state.tally.commands == 2, "each order counts");
	tell(ground, state, 8, Order::Follow);
	state.people[0].health = 0;
	tell(ground, state, 7, Order::Follow);
	check(state.tally.commands == 2, "not to nobody, nor to the dead");
}

void testGrades() {
	State state;
	check(stealthGrade(state) == 50 && teamworkGrade(state) == 90, "with nothing done");
	state.tally.stealthCqbKills = 3;
	check(stealthGrade(state) == 62, "4 for each stealthy close-quarters kill");
	state.tally.stealthKills = 5;
	state.tally.cqbKills = 5;
	check(stealthGrade(state) == 87, "3 for each stealth kill, 2 for each in close quarters");
	state.tally.noticed = 1;
	check(stealthGrade(state) == 84, "3 less for each enemy who noticed");
	state.tally.noticed = 0;
	state.scripts.set(0x52C32394, 2);
	check(stealthGrade(state) == 37, "25 less for each alarm");
	state.scripts.set(0x52C32394, 9);
	check(stealthGrade(state) == 0, "not below 0");
	state.tally.stealthCqbKills = 100;
	state.scripts.set(0x52C32394, 0);
	check(stealthGrade(state) == 100, "nor over 100");
	state.tally.commands = 5;
	check(teamworkGrade(state) == 95, "one more for each command");
	state.tally.commands = 30;
	check(teamworkGrade(state) == 100, "up to 100");
	state.tally.commands = 5;
	state.tally.shots = 1;
	check(teamworkGrade(state) == 55, "40 less once the player has fired");
	// As measured at the end of the first mission: 5 primary, 4 secondary.
	// As measured in the first mission, with three bonus ones of its template.
	const Pool none{0, 3};
	check(objectivesGrade({5, 5}, {0, 4}, none) == 70 && objectivesGrade({5, 5}, {1, 4}, none) == 75 && objectivesGrade({5, 5}, {2, 4}, none) == 81 && objectivesGrade({5, 5}, {3, 4}, none) == 87 && objectivesGrade({5, 5}, {4, 4}, none) == 93, "secondary ones");
	check(objectivesGrade({4, 5}, {0, 4}, none) == 56 && objectivesGrade({3, 5}, {0, 4}, none) == 42 && objectivesGrade({4, 5}, {1, 4}, none) == 61, "primary ones");
	check(objectivesGrade({5, 5}, {0, 4}, {1, 3}) == 72 && objectivesGrade({5, 5}, {0, 4}, {2, 3}) == 74 && objectivesGrade({5, 5}, {0, 4}, {3, 3}) == 77 && objectivesGrade({5, 5}, {4, 4}, {3, 3}) == 100, "bonus ones");
	check(objectivesGrade({2, 2}, {}, {}) == 100 && objectivesGrade({1, 1}, {}, {0, 1}) == 93 && objectivesGrade({1, 1}, {1, 1}, {}) == 100 && objectivesGrade({}, {}, {}) == 0, "what a kind that is not there would have goes to the primary ones");
	check(overallGrade(100, 47, 90, 70) == 75 && overallGrade(25, 47, 50, 70) == 61 && overallGrade(100, 0, 90, 70) == 73 && overallGrade(100, 47, 90, 93) == 90 && overallGrade(100, 47, 90, 42) == 57, "overall, as the game's");
	State aimed;
	check(accuracyGrade(aimed) == 100, "100 without a shot");
	const Grades all = gradesOf(Story{}, aimed);
	check(all == Grades{stealthGrade(aimed), 100, teamworkGrade(aimed), objectivesGrade(Story{}, aimed),
						overallGrade(100, stealthGrade(aimed), teamworkGrade(aimed), objectivesGrade(Story{}, aimed))},
		  "all grades at once, as each alone");
	aimed.tally.mateShots = 3;
	check(accuracyGrade(aimed) == 25 && teamworkGrade(aimed) == 50, "25 once the side has fired, the teammate too, and teamwork 40 less");
	aimed.tally.headShots = 2;
	aimed.tally.mateHeadShots = 3;
	check(accuracyGrade(aimed) == 45, "4 for each kill through the head, of either");
	aimed.tally.torsoKills = 1;
	aimed.tally.mateTorsoKills = 2;
	check(accuracyGrade(aimed) == 54, "3 for each kill through the torso, of either");
	aimed.tally.torsoKills = 0;
	aimed.tally.mateTorsoKills = 0;
	aimed.tally.innocentHits = 5;
	check(accuracyGrade(aimed) == 20, "5 less for each hit on who is no enemy");
	aimed.tally.innocentHits = 0;
	aimed.tally.headShots = 30;
	check(accuracyGrade(aimed) == 100, "not over 100");
	check(letterOf(100) == 'A' && letterOf(75) == 'A' && letterOf(74) == 'B' && letterOf(50) == 'B' && letterOf(49) == 'C' && letterOf(25) == 'C' && letterOf(24) == 'D' && letterOf(0) == 'D', "letters");
}

}  // namespace

int main() {
	testShots();
	testCommands();
	testGrades();
	testObjectives();
	if (failures == 0) {
		std::printf("tally: ok\n");
	}
	return failures == 0 ? 0 : 1;
}
