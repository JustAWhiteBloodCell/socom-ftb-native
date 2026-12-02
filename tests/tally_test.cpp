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

}  // namespace

int main() {
	testShots();
	testCommands();
	if (failures == 0) {
		std::printf("tally: ok\n");
	}
	return failures == 0 ? 0 : 1;
}
