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
	check(state.tally == Tally{2, 1, 0, 0, 0, 0}, "the player's shots and hits, not another's");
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
	state.tally.shots = 65535;
	state.shots = {{{}, {}, kNobody, kThePlayer}};
	count(state, alive(state));
	check(state.tally.shots == 65535, "16 bits, as the game keeps them");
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
	check(letterOf(100) == 'A' && letterOf(75) == 'A' && letterOf(74) == 'B' && letterOf(50) == 'B' && letterOf(49) == 'C' && letterOf(25) == 'C' && letterOf(24) == 'D' && letterOf(0) == 'D', "letters");
}

}  // namespace

int main() {
	testShots();
	testCommands();
	testGrades();
	if (failures == 0) {
		std::printf("tally: ok\n");
	}
	return failures == 0 ? 0 : 1;
}
