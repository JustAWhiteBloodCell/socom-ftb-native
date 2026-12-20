#include <algorithm>
#include <cmath>
#include <cstdio>
#include <numeric>
#include <set>
#include <span>
#include <string>

#include "sim/action.h"
#include "sim/combat.h"
#include "sim/combat_scatter.h"
#include "sim/people.h"
#include "sim/rules.h"
#include "sim/save.h"

using namespace socom;
using namespace socom::sim;

const ConeScatter kScatter;
using formats::Mission;

namespace {

const Rules kRules = rules::all();

int failures = 0;

void check(bool ok, const std::string &what) {
	if (!ok) {
		std::fprintf(stderr, "FAILED: %s\n", what.c_str());
		++failures;
	}
}

formats::CollisionPolygon floorOf(float size) { return {{{-size, 0, -size}, {-size, 0, size}, {size, 0, size}, {size, 0, -size}}, 12}; }
formats::CollisionPolygon wall(float z) { return {{{500, 0, z}, {-500, 0, z}, {-500, 100, z}, {500, 100, z}}, 12}; }

enum : std::uint32_t { kTake = 2, kRestrain = 3, kPickUp = 5, kPhotograph = 6, kDemolish = 8 };

Mission::Task task(std::uint32_t kind, std::uint32_t variable, std::uint32_t node, std::uint32_t title = 0) {
	Mission::Task out;
	out.kind = kind;
	out.variable = variable;
	out.node = node;
	out.title = title;
	return out;
}

// One task of each sort, all of one objective in sets of their own. The player stands at 0 and looks along +z.
Story story() {
	Story out;
	out.mission.tasks = {task(kRestrain, 100, 0), task(kPickUp, 101, 1), task(kPhotograph, 102, 2), task(kDemolish, 103, 3)};
	out.mission.tasks[0].group = 0;
	out.mission.groups.resize(1);
	Mission::Objective objective;
	objective.variable = 200;
	objective.active = 201;
	objective.primary = objective.fromStart = true;
	objective.sets = {{0}, {1}, {2}, {3}};
	out.mission.objectives = {objective};
	out.places = {{1, {0, 5, 500}}, {2, {0, 15, 600}}, {3, {0, 5, 700}}};
	return out;
}

struct World {
	Ground ground{std::vector{floorOf(2000)}};
	Story of = story();
	State state;
	Arsenal arsenal;
	Skipped skipped;
	Rules rules = kRules;

	World() { restart(); }
	void restart() {
		state = start(ground, {0, 1, 0}, 0);
		Person person;
		person.name = 7;
		person.position = {0, 0, 300};
		person.asleep = false;
		state.people = {person};
		begin(of, state);
		state.people[0].group = 0;
		state.scripts.set(100, 0);
		arsenal.weapon.emplace();
		arsenal.weapon->rounds = 30;
		arsenal.weapon->farthest = 100;
	}
	void run(const Input &input, int steps) {
		for (int i = 0; i < steps; ++i) {
			step(ground, rules, state, input);
			step(ground, rules, kScatter, arsenal, state, input);
			act(ground, rules, of, state, input);
			step(of, rules, state, skipped);
		}
	}
	void tap(int steps = 6) {
		Input input;
		input.reload = true;
		run(input, steps);
		run({}, 1);
	}
	Offer offer() const { return offered(ground, rules, of, state); }
};

void testRestraining() {
	World w;
	const auto at = [&](float x, float z) {
		w.restart();
		w.state.people[0].position = {x, 0, z};
		return w.offer().act == Act::Restrain;
	};
	// docs/re/gameplay-missions.md: up to 25 and about 75 degrees.
	check(at(0, 20) && at(0, 24.5f) && !at(0, 25.5f), "near enough");
	check(at(-18, 8) && at(18, 8) && !at(18, 2) && !at(0, -10), "ahead");
	check(at(0, 20), "so it is");
	w.state.people[0].restrained = true;
	check(!at(0, 400) && w.offer().act == Act::None, "far");
	at(0, 20);
	w.state.people[0].health = 0;
	check(w.offer().act == Act::None, "not the dead");
	at(0, 20);
	w.state.people[0].group = kNoGroup;
	check(w.offer().act == Act::None, "nor who is no task, from here");
	at(0, 20);
	w.state.player.health = 0;
	check(w.offer().act == Act::None, "nor by the dead");

	at(0, 20);
	w.tap();
	check(w.state.player.acting == Act::Restrain && !w.state.people[0].restrained, "begun");
	Input going;
	going.stickY = 0;
	const Vector before = w.state.player.position;
	w.run(going, 100);
	check(w.state.player.position == before && w.offer().act == Act::None, "goes nowhere in the meantime");
	check(!w.state.people[0].restrained, "not yet");
	w.run({}, 75);
	check(w.state.people[0].restrained && w.state.player.acting == Act::None && value(w.state, 100) == 1, "after 2.8 s, and the task is done");
	check(w.state.tally.captured == ((w.state.people[0].side & kEnemy) != 0 && (w.state.people[0].side & kFriend) == 0 ? 1 : 0), "counted as captured if an enemy");
	check(w.offer().act == Act::None, "once");
	w.run(going, 30);
	check(w.state.player.position[2] > 10, "and goes on");

	// Someone armed: docs/re/gameplay-missions.md. Unaware they are killed, else struck down until they give up.
	const auto foe = [&](float z, bool alarmed) {
		at(0, z);
		w.state.people[0].group = kNoGroup;
		w.state.people[0].mind.alarmed = alarmed;
		return w.offer();
	};
	check(foe(15, false) == Offer{Act::Stab, 0} && foe(19, false).act == Act::None && foe(20, true) == Offer{Act::Strike, 0} && foe(23, true).act == Act::None, "near enough");
	foe(15, false);
	w.tap();
	check(w.state.people[0].health == 1 && w.state.player.acting == Act::Stab, "the knife");
	w.state.people[0].yaw = 1;
	w.run({}, 20);
	const Person &stabbed = w.state.people[0];
	check(stabbed.health == 0 && stabbed.death == kStabbedDown && w.state.player.acting == Act::Stab, "kills, soon");
	check(w.state.tally.kills == 1 && w.state.tally.cqbKills == 1 && w.state.tally.stealthCqbKills == 1, "counted once, as a stealthy close-quarters kill");
	check(w.state.player.position[0] == stabbed.position[0] && w.state.player.position[2] == stabbed.position[2] && std::abs(w.state.player.yaw - 1) < 0.01f, "where they stand, and as they do");
	w.run({}, 180);
	check(w.state.player.acting == Act::Stab, "and holds them");
	w.run({}, 20);
	check(w.state.player.acting == Act::None, "for 3.4 s");
	w.restart();
	foe(15, true);
	w.tap();
	w.run({}, 4);
	check(w.state.people[0].reels > 1 && w.state.people[0].health == 1 && w.state.people[0].blows == 1 && w.state.people[0].mind.alarmed, "struck down, unhurt");
	w.run({}, 60);
	check(w.state.people[0].blows == 1 && w.state.player.acting == Act::Strike, "once");
	w.run({}, 60);
	check(w.state.player.acting == Act::None, "and is over");
	w.restart();
	foe(15, true);
	w.state.player.acting = Act::Strike;
	w.state.player.actingOn = 0;
	w.state.player.actingLeft = rules::kStriking;
	w.state.people[0].position = {0, 0, 40};
	w.run({}, 120);
	check(w.state.people[0].blows == 0 && w.state.people[0].reels == 0, "missed");
	foe(15, true);
	w.state.people[0].blows = 3;
	w.tap();
	w.run({}, 20);
	check(w.state.people[0].blows == 4 && !w.state.people[0].surrendered, "enough of them");
	w.state.people[0].reels = 0;
	w.run({}, 110);
	check(w.state.people[0].surrendered && w.offer() == Offer{Act::Restrain, 0}, "gives up once up again, and can be restrained then");
	foe(15, true);
	w.state.people[0].group = 0;
	check(w.offer() == Offer{Act::Restrain, 0}, "who is to be found does not fight");
	w.of.mission.tasks[0].kind = kTake;
	check(w.offer() == Offer{Act::Strike, 0}, "who is to be taken does");
	w.state.people[0].surrendered = true;
	check(w.offer() == Offer{Act::Restrain, 0}, "until they give up");
	w.of.mission.tasks[0].kind = kRestrain;

	// Who lies wounded: docs/re/gameplay-missions.md.
	at(0, 20);
	w.state.people[0].health = 0;
	check(w.offer().act == Act::None, "an enemy is not healed");
	w.state.people[0].side = kFriend;
	check(w.offer() == Offer{Act::Heal, 0}, "one of one's own is");
	w.state.people[0].position = {0, 0, 26};
	check(w.offer().act == Act::None, "near by");
	w.state.people[0].position = {0, 0, 24};
	w.tap();
	check(w.state.people[0].health == 0.75f && w.state.player.acting == Act::Heal && value(w.state, 0xCE55F006) == 1 && w.state.people[0].flinch == Clip::None, "at once, and counted");
	w.run({}, 245);
	check(w.state.player.acting == Act::None, "the player is busy for 4 s");
	heal(w.state, 0);
	heal(w.state, 9);
	check(value(w.state, 0xCE55F006) == 1 && w.state.people[0].health == 0.75f, "once");

	// The teammate: docs/re/gameplay-ai.md, helping them up.
	at(0, 20);
	w.of.teammate = w.state.people[0].name;
	w.state.people[0].side = kMateSide;
	w.state.people[0].group = kNoGroup;
	check(w.offer().act == Act::None, "nothing while they are whole");
	w.state.people[0].health = 0;
	w.rules.mateWaits = 0;
	check(w.offer().act == Act::None, "nor in a game that kills them at 0 (O43)");
	w.rules = kRules;
	w.run({}, 60);
	check(w.state.mateDown > 0.9f && w.offer() == Offer{Act::Heal, 0}, "down");
	w.tap();
	check(w.state.people[0].health == 0.75f && w.state.people[0].flinch == kRises && w.state.people[0].reels > 6, "gets up");
	w.run({}, 60 * 25);
	check(w.state.mateDown == 0 && w.state.failure == Failure::None, "and the mission is not lost");
	w.state.people[0].flinch = Clip::None;
	w.state.people[0].reels = 0;
	check(w.offer() == Offer{Act::Heal, 0}, "hurt");
	w.tap();
	check(w.state.people[0].health == 1 && w.state.people[0].flinch == Clip::None, "whole");
	w.run({}, 240);
	check(w.offer().act == Act::None, "and then no more");
	w.state.people[0].health = 0.5f;
	w.state.people[0].position = {0, 0, 26};
	check(w.offer().act == Act::None, "near by too");
	w.of.teammate = 0;
	w.state.failure = Failure::None;

	// A friend with a name, but not others.
	at(0, 20);
	w.state.people[0].group = kNoGroup;
	w.state.people[0].side = kFriend;
	check(w.offer().act == Act::Restrain, "a friend");
	w.of.teammate = w.state.people[0].name;
	check(w.offer().act == Act::None, "the teammate");
	w.of.teammate = 0;
	w.state.people[0].side = kEnemy;
	check(w.offer().act != Act::Restrain, "no friend");
	w.state.people[0].surrendered = true;
	check(w.offer().act == Act::Restrain, "who surrendered");
	w.state.people[0].surrendered = false;
	// The nearest of two.
	at(0, 20);
	w.state.people.push_back(w.state.people[0]);
	w.state.people[1].position = {0, 0, 10};
	check(w.offer() == Offer{Act::Restrain, 1}, "the nearest");
	// A long press is none, and reloads.
	at(0, 20);
	w.state.player.gun.rounds = 5;
	w.state.player.gun.reserve = 90;
	w.tap(25);
	check(w.state.player.acting == Act::None && w.state.player.gun.rounds == 30, "a long press");
	w.tap(11);
	check(w.state.player.acting == Act::None, "0.18 s is too long");
	w.tap(9);
	check(w.state.player.acting == Act::Restrain, "0.15 s is not");
	// Who dies meanwhile is not restrained.
	w.state.people[0].health = 0;
	w.run({}, 200);
	check(!w.state.people[0].restrained, "died");
	at(0, 20);
	w.tap();
	w.state.player.health = 0;
	w.run({}, 200);
	check(!w.state.people[0].restrained && w.state.player.acting == Act::None, "died oneself");
}

void testFinding() {
	World w;
	const auto near = [&](float right, float ahead, float up = 5) {
		w.restart();
		w.of.places[1] = {-right, up, ahead};
		return w.offer() == Offer{Act::Intel, 1};
	};
	check(near(3, 20) && near(3, 27.9f) && !near(3, 28.1f) && !near(3, -1), "ahead");
	check(near(9, 20) && near(-3, 20) && !near(9.8f, 20) && !near(-3.8f, 20), "and not too far aside");
	check(!near(3, 20, 25) && !near(3, 20, -25), "nor up or down");
	near(3, 20);
	w.tap();
	check(value(w.state, 101) == 0, "not at once");
	w.run({}, 62);
	check(value(w.state, 101) == 1 && w.state.handled == std::vector<std::uint32_t>{1}, "picked up");
	check(w.offer().act == Act::None, "once");
	// What is not there has no variable, and cannot be taken.
	near(3, 20);
	w.state.scripts.variables.erase(101);
	check(w.offer().act == Act::None, "not in this run");
	near(3, 20);
	w.of.places.erase(1);
	check(w.offer().act == Act::None, "nowhere");
	// Done in some other way, or taken though the story has not seen it yet.
	near(3, 20);
	w.state.scripts.set(101, 1);
	check(w.offer().act == Act::None, "done");
	near(3, 20);
	w.state.handled = {1};
	check(w.offer().act == Act::None, "taken");
	// The nearest of two; and not while falling.
	near(3, 20);
	w.of.mission.tasks.push_back(task(kPickUp, 109, 9));
	w.state.scripts.set(109, 0);
	w.of.places[9] = {-3, 5, 10};
	check(w.offer() == Offer{Act::Intel, 4}, "the nearest");
	w.of.places[9] = {-3, 5, 25};
	check(w.offer() == Offer{Act::Intel, 1}, "whatever the order");
	w.state.player.grounded = false;
	check(w.offer().act == Act::None, "not while falling");
	w.of = story();
	// A press on the wheel is none.
	near(3, 20);
	Input wheel;
	wheel.mode = true;
	w.run(wheel, 25);
	wheel.reload = true;
	w.run(wheel, 5);
	w.run({}, 1);
	check(w.state.player.acting == Act::None, "what is chosen on the wheel");
	// Without a group nobody is a task's, whatever number that has.
	w.restart();
	w.state.people[0].position = {0, 0, 20};
	w.state.people[0].group = kNoGroup;
	w.of.mission.tasks[0].group = kNoGroup;
	check(w.offer().act != Act::Restrain, "no group");
	w.of = story();
	// Somebody to be restrained comes first.
	near(3, 20);
	w.state.people[0].position = {0, 0, 20};
	check(w.offer().act == Act::Restrain, "people first");
}

void testCharges() {
	World w;
	const auto near = [&](float right, float ahead, float up = 5) {
		w.restart();
		w.of.places[3] = {-right, up, ahead};
		return w.offer() == Offer{Act::Charge, 3};
	};
	check(near(4, 14) && near(4, 24) && !near(4, 40) && !near(4, -20), "as far as in the game");
	check(near(-3, 20) && near(11, 20) && !near(-5, 20) && !near(13, 20) && !near(4, 20, 25), "in sight");
	near(4, 20);
	w.tap(3);
	w.run({}, 70);
	check(w.state.charges.size() == 1 && value(w.state, 103) == 0, "planted");
	check(w.offer().act == Act::None, "one is enough");
	w.run({}, static_cast<int>(9.62f * 60) - 70 - 6);
	check(value(w.state, 103) == 0, "planting is not all");
	w.run({}, 15);
	check(value(w.state, 103) == 1 && w.state.charges.empty(), "when it goes off it is done");
	// Several, each in its time.
	w.restart();
	w.state.charges = {{3, 0.5f}, {2, 1}, {99, 0.2f}};
	w.run({}, 35);
	check(w.state.handled == std::vector<std::uint32_t>{3} && w.state.charges.size() == 1, "one after another, and what is none is nothing");
}

void testUsing() {
	World w;
	const auto near = [&](float right, float ahead, float up = 5, std::uint32_t how = 2) {
		w.of.usables = {{9, 300, how, 15, 10}};
		w.restart();
		w.of.places[9] = {-right, up, ahead};
		return w.offer() == Offer{Act::Use, 0};
	};
	check(near(3, 10) && !near(3, 16) && !near(3, -1) && !near(12, 5) && !near(3, 10, 12) && !near(3, 10, 5, 11), "in reach, and of a sort that is known");
	check(near(3, 10), "so it is");
	for (const std::uint32_t no : {1u, 2u, 3u}) {
		w.state.scripts.set(300, no);
		check(w.offer().act == Act::None, "not when its variable is " + std::to_string(no));
	}
	near(3, 10, 5, 0);
	w.tap();
	check(w.state.player.acting == Act::Use && value(w.state, 300) == 0, "begun");
	w.run({}, 62);
	check(value(w.state, 300) == 1 && w.offer().act == Act::None, "used, once");
	// With a script of its own, which sets that variable or does not.
	for (const bool sets : {true, false}) {
		near(3, 10);
		w.of.usables[0].script = 50;
		formats::Script script{50, false, {300, 310}, {{0, true, {{static_cast<std::uint16_t>(formats::Op::Valve), {1, 1, 0x20B}, {}, 0, 0}}}}};
		if (sets) {
			script.blocks[0].commands.push_back({static_cast<std::uint16_t>(formats::Op::Valve), {0, 1, 0x30B}, {}, 0, 0});
		}
		w.of.program.scripts = {script};
		w.restart();
		w.of.places[9] = {-3, 5, 10};
		w.tap();
		w.run({}, 65);
		check(value(w.state, 310) == 1 && value(w.state, 300) == (sets ? 1u : 0u), "a script is started for it");
	}
	// A door is what the crosshair is on, and shut again as it was opened.
	{
		World d;
		const formats::CollisionPolygon leaf{{{-20, 0, 30}, {0, 0, 30}, {0, 60, 30}, {-20, 60, 30}}, 12, 9};
		d.ground = Ground(std::vector{floorOf(2000), leaf});
		d.of.usables = {{9, 300, 0, 30, -1, 50}};
		d.of.program.scripts = {{50, false, {300}, {{0, true, {{static_cast<std::uint16_t>(formats::Op::Valve), {0, 1, 0x30B}, {}, 0, 0}}}}}};
		const auto at = [&](float x, float z, float yaw = 0) {
			d.restart();
			d.state.player.position = {x, 1, z};
			d.state.player.yaw = yaw;
			return d.offer() == Offer{Act::Use, 0};
		};
		check(at(-10, 0) && at(-10, -10) && !at(-10, -12) && at(-10, 15), "as far as in the game");
		check(at(-15, 0) && at(3, 0) && !at(-19, 0) && !at(6, 0) && !at(-10, 0, 3) && at(-10, 60, 3.1415927f), "what one looks at, from both sides");
		check(at(-10, 0), "so it is");
		d.tap();
		d.run({}, 30);
		check(value(d.state, 300) == 0, "it takes a while");
		d.run({}, 15);
		check(value(d.state, 300) == 1 && d.offer() == Offer{Act::Use, 0}, "and again");
		// A game whose doors open sooner.
		d.rules.opening = 0.1f;
		check(at(-10, 0), "another game's door");
		d.tap();
		d.run({}, 1);
		check(value(d.state, 300) == 0, "is not opened at once");
		d.run({}, 6);
		check(value(d.state, 300) == 1, "but sooner, by its rules");
		d.rules = kRules;
		for (const std::uint32_t no : {2u, 3u}) {
			d.state.scripts.set(300, no);
			check(d.offer().act == Act::None, "not when its variable is " + std::to_string(no));
		}
		d.ground = Ground(std::vector{floorOf(2000), wall(25), leaf});
		check(!at(-10, 0), "not through a wall");
	}
	// A place for a satchel is what the crosshair is on too, by the node that one sees of it.
	{
		World d;
		const formats::CollisionPolygon leaf{{{-20, 0, 30}, {0, 0, 30}, {0, 60, 30}, {-20, 60, 30}}, 12, 8};
		d.ground = Ground(std::vector{floorOf(2000), leaf});
		d.of.usables = {{9, 300, 2, 30, -1, 50, true, 0, 8}};
		d.of.program.scripts = {{50, false, {300, 310}, {{0, true, {{static_cast<std::uint16_t>(formats::Op::Valve), {1, 1, 0x20B}, {}, 0, 0}}}}}};
		const auto at = [&](float z) {
			d.restart();
			d.state.player.position = {-10, 1, z};
			return d.offer() == Offer{Act::Use, 0};
		};
		// A node that the crosshair cannot be on is in reach by its place.
		check(at(0) && !at(-12) && plantable(d.ground, d.of, d.state) == 9, "as near as doors, or from far for the teammate");
		at(-200);
		check(plantable(d.ground, d.of, d.state) == 9, "however far");
		d.state.player.yaw = 3;
		check(plantable(d.ground, d.of, d.state) == 0, "not where one does not look");
		at(0);
		d.tap();
		d.run({}, 30);
		check(d.state.satchels.empty() && d.state.player.acting == Act::Use, "planting");
		d.run({}, 8);
		check(d.state.satchels.size() == 1 && !d.state.player.satchel && d.offer().act == Act::None && plantable(d.ground, d.of, d.state) == 0, "planted, not twice");
		d.run({}, 3);
		check(value(d.state, 310) == 1, "its script begins, once");
		d.state.scripts.set(310, 0);
		d.run({}, 690);
		check(d.state.satchels.size() == 1, "it lasts");
		d.run({}, 20);
		check(value(d.state, 310) == 0 && d.state.satchels.empty(), "and goes off");
		at(0);
		d.state.player.satchel = false;
		d.tap();
		check(d.offer() == Offer{Act::Use, 0} && d.state.player.acting == Act::None, "without one the player cannot");
		check(plantable(d.ground, d.of, d.state) == 9, "but the teammate can");
		d.state.satchels = {{9, {}, rules::kSatchel}};
		d.run({}, 3);
		check(value(d.state, 310) == 1, "whoever planted it");
		d.state.satchels.clear();
		d.of.usables[0].script = 0;
		d.state.satchels = {{9, {}, 0.01f}};
		d.state.scripts.set(300, 0);
		d.run({}, 2);
		check(value(d.state, 300) == 1, "without a script it is used when it goes off");
		d.state.scripts.set(300, 3);
		check(plantable(d.ground, d.of, d.state) == 0, "not when its variable is not 0");
		d.of.usables[0].how = 11;
		check(!at(0), "one of another way is for charges");
		// A task's is done, and takes no charge.
		d.of.usables = {{3, 103, 2, 30, -1, 0, true}};
		d.of.places[3] = {-10, 5, 20};
		check(at(0), "a task's place");
		d.tap();
		d.run({}, 45);
		check(d.state.satchels.size() == 1 && d.state.charges.empty(), "takes a satchel");
		d.run({}, 710);
		check(d.state.handled == std::vector<std::uint32_t>{3} && value(d.state, 103) == 1, "and is done");
	}
	// Who uses what: docs/re/actions.md.
	{
		World d;
		const formats::CollisionPolygon leaf{{{-20, 0, 30}, {0, 0, 30}, {0, 60, 30}, {-20, 60, 30}}, 12, 8};
		d.ground = Ground(std::vector{floorOf(2000), leaf});
		d.of.usables = {{9, 300, 2, 30, -1, 50, false, 0, 8, 0x200000}};
		d.of.places[9] = {-10, 5, 25};
		d.of.program.scripts = {{50, false, {300, 310}, {{0, true, {{static_cast<std::uint16_t>(formats::Op::Valve), {0, 1, 0x20B}, {}, 0, 0}, {static_cast<std::uint16_t>(formats::Op::Valve), {1, 1, 0x20B}, {}, 0, 0}}}}}};
		const auto at = [&] {
			d.restart();
			d.state.player.position = {-10 - rules::kPickRight, 1, 10};
			return d.offer();
		};
		check(at().act == Act::None && plantable(d.ground, d.of, d.state) == 9, "the teammate's only");
		d.state.satchels = {{9, {}, rules::kSatchel}};
		d.run({}, 3);
		check(d.state.satchels.empty() && value(d.state, 310) == 1 && value(d.state, 300) == 1 && plantable(d.ground, d.of, d.state) == 0, "used, at once");
		d.of.usables[0].sides = 0x100000;
		check(at() == Offer{Act::Use, 0} && plantable(d.ground, d.of, d.state) == 0, "the player's only");
		d.of.mission.tasks.push_back(task(7, 104, 9));
		d.of.mission.objectives[0].sets.push_back({4});
		check(at() == Offer{Act::Use, 0}, "one that is to be put out of use");
		d.of.mission.objectives[0].possible = 400;
		check(at().act == Act::None, "not before it can be");
		d.of.mission.objectives[0].possible = 0;
		d.of.mission.tasks.back().kind = kPickUp;
		check(at().act != Act::Use, "other tasks have their own way");
	}
	// The teammate's, where the crosshair cannot be on it: by its place, as near as its radius (actions.md, FTB1's ways).
	{
		World d;
		d.of.usables = {{9, 300, 2, 20, -1, 50, false, 0, 0, 0x200000}};
		d.of.program.scripts = {{50, false, {300, 310}, {{0, true, {{static_cast<std::uint16_t>(formats::Op::Valve), {1, 1, 0x20B}, {}, 0, 0}}}}}};
		const auto order = [&](float right, float ahead) {
			d.restart();
			d.of.places[9] = {-(rules::kEyeRight + right), 5, ahead};
			return plantable(d.ground, d.of, d.state);
		};
		check(order(0, 15) == 9 && order(6, 15) == 9, "before the player, within its radius");
		check(order(0, 25) == 0 && order(12, 15) == 0 && order(0, -5) == 0, "not too far, aside or behind");
		check(d.offer().act == Act::None, "and not the player's");
		d.ground = Ground(std::vector{floorOf(2000), formats::CollisionPolygon{{{-20, 0, -60}, {0, 0, -60}, {0, 60, -60}, {-20, 60, -60}}, 12, 9}});
		check(order(0, 15) == 0, "what the crosshair can be on, only by the crosshair");
	}
	// Those that mean something: a script asks at the variable, or they tell of what one asks at.
	const formats::Script asks{51, true, {310, 320}, {{0, true, {{static_cast<std::uint16_t>(formats::Op::WaitUntil), {0x300, 0}, {{static_cast<std::uint16_t>(formats::Op::Valve), {0, 1, 0x202}, {}, 0, 0}}, 0, 0}}}}};
	const formats::Usable tells{9, 300, 2, 15, 10, 50}, looked{8, 310, 2, 15, 10, 0}, neither{8, 320, 2, 15, 10, 52};
	w.of.program.scripts.push_back(asks);
	check(meaningful(w.of.mission, w.of.program, {tells, looked, neither}) == std::vector{tells, looked}, "those that mean something");
	w.of.program.scripts = {asks};
	check(meaningful(w.of.mission, w.of.program, {tells, looked, neither}) == std::vector{looked}, "without the script");
	w.of.program.scripts.clear();
	// What a task is about has the task's ways, and is told of too.
	w.of.usables = {{1, 301, 2, 15, 10}, {3, 303, 11, 30, -1}};
	w.restart();
	w.of.places[1] = {-3, 5, 10};
	check(w.offer() == Offer{Act::Intel, 1}, "a task's");
	w.tap();
	w.run({}, 62);
	check(value(w.state, 101) == 1 && value(w.state, 301) == 1, "both");
	w.state.charges = {{3, 0.1f}};
	w.run({}, 10);
	check(value(w.state, 303) == 1, "a charge's");
	// Not until the objective can be done.
	w.of.places[3] = {-4, 5, 20};
	w.of.places[1] = {0, 5, 500};
	w.of.mission.objectives[0].possible = 400;
	w.restart();
	check(value(w.state, 400) == 0 && w.offer().act == Act::None, "not possible, as it is not from the start");
	w.state.scripts.set(400, 1);
	check(w.offer() == Offer{Act::Charge, 3}, "possible");
	formats::Command makes;
	makes.number = static_cast<std::uint16_t>(formats::Op::Valve);
	makes.operands = {0, 1, 0x20B};
	w.of.program.scripts = {{7, false, {400, 302}, {{1, false, {makes}}}}};
	w.restart();
	check(value(w.state, 400) == 0 && w.offer().act == Act::None, "a script will say");
	w.of.mission.objectives[0].possibleFromStart = true;
	w.restart();
	check(value(w.state, 400) == 1, "from the start");
	// What scripts look at, and what tasks are about.
	formats::Command looks = makes;
	looks.operands = {1, 1, 0x202};
	formats::Command when;
	when.number = static_cast<std::uint16_t>(formats::Op::WaitUntil);
	when.conditions = {looks};
	w.of.program.scripts[0].blocks[0].commands.push_back(when);
	const auto kept = meaningful(w.of.mission, w.of.program, {{50, 302, 2, 15, 10}, {51, 400, 2, 15, 10}, {3, 303, 2, 15, 10}});
	check(kept.size() == 2 && kept[0].variable == 302 && kept[1].node == 3, "what means something");
}

void testCalling() {
	constexpr std::uint32_t kBombs = 0x0332B307;
	World w;
	formats::Script script{kBombs, false, {0, 77}, {}};
	script.blocks = {{1, true, {{static_cast<std::uint16_t>(formats::Op::Fire), {1u << 16, 0xF9, 0, 0, 0, 0, 0, 0}, {}, 0, 0}}}};
	w.of.program.scripts = {script};
	w.of.regions.skies = {{{-2000, -2000}, 400, 400, std::vector<bool>(160'000, true)}};
	Input open, fire;
	open.mode = fire.fire = true;
	const auto look = [&] {
		w.restart();
		w.run(open, 25);
		Input triangle = open;
		triangle.stance = true;
		w.run(triangle, 2);
		w.run({}, 2);
		w.state.player.pitch = -0.1f;
	};
	look();
	w.run(fire, 100);
	check(w.state.called.held > 1.6f && w.state.called.held < 1.7f && w.state.called.strikes == 1, "for as long as it is held");
	w.run({}, 1);
	check(w.state.called.held == 0 && w.state.player.binoculars, "let go of it begins anew");
	w.run(fire, 182);
	check(w.state.called.strikes == 0 && w.state.called.held < -16.9f && !w.state.player.binoculars && !w.state.player.freeLook, "called");
	check(w.state.called.place[2] > 50 && std::abs(w.state.called.place[1]) < 1, "to where one looks");
	w.run({}, 1);
	check(w.state.called.strikes == 0, "once");
	look();
	w.state.called.strikes = 0;
	w.run(fire, 200);
	check(w.state.called.held == 0, "there is none");
	look();
	w.state.called.held = -0.5f;
	w.run(fire, 20);
	check(w.state.called.held < 0, "not so soon again");
	w.run(fire, 20);
	check(w.state.called.held > 0, "but then");
	look();
	w.of.regions.skies[0].open.assign(160'000, false);
	w.run(fire, 200);
	check(w.state.called.strikes == 1 && w.state.called.held == 0, "not under a roof");
	w.of.regions.skies[0].open.assign(160'000, true);
	look();
	w.state.player.pitch = 0.5f;
	w.run(fire, 200);
	check(w.state.called.strikes == 1, "nor to the sky");
	look();
	w.of.program.scripts.clear();
	w.run(fire, 200);
	check(w.state.called.strikes == 1, "nor where a mission has none");
	w.of.program.scripts = {script};
	w.restart();
	w.run(fire, 200);
	check(w.state.called.strikes == 1 && w.state.called.held == 0, "nor without the binoculars");
}

void testDropping() {
	World w;
	w.of.regions.skies = {{{-2000, -2000}, 400, 400, std::vector<bool>(160'000, true)}};
	Input open, square;
	open.mode = square.reload = true;
	const auto look = [&] {
		w.restart();
		w.run(open, 25);
		Input triangle = open;
		triangle.stance = true;
		w.run(triangle, 2);
		w.run({}, 2);
		w.state.player.pitch = -0.1f;
	};
	look();
	w.run(square, 100);
	check(w.state.called.dropHeld > 1.6f && w.state.called.dropHeld < 1.7f && w.state.called.held == 0, "square fills the drop's bar, and not the strike's");
	w.run(square, 82);
	check(w.state.called.drops == 0 && w.state.called.strikes == 1 && w.state.called.dropHeld < -16.9f && !w.state.player.binoculars, "called");
	check(w.state.called.dropping >= 0 && w.state.called.dropAt[2] > 50 && !w.state.called.supplying, "it comes to where one looks");
	w.run({}, 9 * 60);
	check(w.state.called.dropping > 9 && !w.state.called.supplying, "on the way");
	w.run({}, 8 * 60);
	check(w.state.called.supplying && w.state.called.dropping < 0, "it lands, and its armory is open");
	sim::leaveDrop(w.state);
	check(!w.state.called.supplying, "until it is left");
	look();
	w.state.called.drops = 0;
	w.run(square, 200);
	check(w.state.called.drops == 0 && w.state.called.dropHeld == 0, "there is no other");
	look();
	w.state.called.drops = 1;
	w.of.regions.skies[0].open.assign(160'000, false);
	w.run(square, 200);
	check(w.state.called.drops == 1, "nor under a roof");
}

void testPhotos() {
	World w;
	Input open;
	open.mode = true;
	const auto look = [&](const Vector &place) {
		w.restart();
		w.of.places[2] = place;
		w.run(open, 25);
		Input triangle = open;
		triangle.stance = true;
		w.run(triangle, 2);
		w.run({}, 2);
		check(w.state.player.binoculars && w.state.player.freeLook && w.state.player.change == 0, "up to the eyes");
		return w.offer() == Offer{Act::Photo, 2};
	};
	// Straight ahead of the eye, which looks down a little.
	check(look({-3.99f, 18, 60}) && look({-3.99f, 18, 100}) && !look({-3.99f, 18, 125}), "how far");
	check(look({-10, 18, 60}) && !look({-18, 18, 60}) && !look({10, 18, 60}) && !look({-3.99f, 40, 60}) && !look({-3.99f, 18, -60}), "in the middle of the view");
	check(look({-3.99f, 18, 60}), "so it is");
	Input circle;
	circle.circle = true;
	w.run(circle, 1);
	check(w.state.handled == std::vector<std::uint32_t>{2} && value(w.state, 102) == 1, "taken at once");
	check(w.offer().act == Act::None, "once");
	// Held since before it is not pressed.
	look({-3.99f, 18, -60});
	w.run(circle, 3);
	w.of.places[2] = {-3.99f, 18, 60};
	w.run(circle, 3);
	check(w.state.handled.empty(), "held");
	w.run({}, 1);
	w.tap();
	check(w.state.handled.empty(), "nor the button for other things");
	w.ground = Ground(std::vector{floorOf(2000), wall(30)});
	check(!look({-3.99f, 18, 60}), "not through a wall");
	w.ground = Ground(std::vector{floorOf(2000), wall(55)});
	check(look({-3.99f, 18, 60}), "but on one");
	w.ground = Ground(std::vector{floorOf(2000)});
	// Looking they do nothing else.
	look({-3.99f, 18, 60});
	Input all;
	all.fire = all.lock = all.reload = all.freeLook = true;
	all.stickY = 0;
	w.state.player.gun.ready = 5;
	const Vector before = w.state.player.position;
	w.run(all, 30);
	check(w.state.player.position == before && w.state.player.pitch > rules::kPitchRest && w.state.player.gun.rounds == 0, "only look");
	check(w.state.player.binoculars && w.state.player.freeLook, "on");
	Input triangle;
	triangle.stance = true;
	w.run(triangle, 2);
	check(!w.state.player.binoculars && !w.state.player.freeLook && w.state.player.change == 0, "put away, without changing the stance");
	w.run({}, 1);
	w.run(triangle, 2);
	check(w.state.player.change > 0, "which the next press does");
	// Without them circle is no photo.
	w.restart();
	w.of.places[2] = {-3.99f, 18, 60};
	w.run(circle, 3);
	check(w.state.handled.empty(), "only through them");
}

void testRuns() {
	Story of;
	of.mission.tasks = {task(kPickUp, 1, 1, 5), task(kPickUp, 2, 2, 5), task(kPickUp, 3, 3, 5), task(kPhotograph, 4, 4, 6), task(kPhotograph, 5, 5, 6), task(kPhotograph, 6, 6, 0), task(kPhotograph, 7, 7, 0),
						task(kDemolish, 8, 8, 9), task(kDemolish, 9, 9, 9), task(kPickUp, 10, 10, 5), task(kPickUp, 11, 11, 6)};
	Mission::Objective objective;
	objective.sets = {{0, 1, 2}, {3, 4}, {5, 6}, {7, 8}, {9, 10}, {}};
	of.mission.objectives = {objective};
	// As many as an objective says, one to a set, round and round.
	const auto counts = [&](const std::vector<bool> &one) {
		std::vector<std::ptrdiff_t> out;
		for (const std::vector<std::size_t> &set : of.mission.objectives[0].sets) {
			out.push_back(std::ranges::count_if(set, [&](std::size_t number) { return one[number]; }));
		}
		return out;
	};
	std::set<std::vector<bool>> all;
	std::set<std::ptrdiff_t> totals;
	for (std::uint64_t seed = 0; seed < 120; ++seed) {
		of.mission.objectives[0].amount = {3, 2};
		const auto few = tasksThere(of.mission, seed);
		const auto total = std::ranges::count(few, true);
		check(total >= 3 && total <= 5 && std::ranges::max(counts(few)) == 1, "no second one of a set before the others");
		check(tasksThere(of.mission, seed) == few, "by the seed");
		all.insert(few);
		totals.insert(total);
		of.mission.objectives[0].amount = {7, 0};
		const auto more = counts(tasksThere(of.mission, seed));
		check(std::ranges::min(std::span(more).first(5)) == 1 && std::accumulate(more.begin(), more.end(), std::ptrdiff_t{0}) == 7, "then second ones");
		of.mission.objectives[0].amount = {40, 3};
		check(std::ranges::count(tasksThere(of.mission, seed), true) == 11, "not more than there are");
		of.mission.objectives[0].amount = {};
		check(std::ranges::count(tasksThere(of.mission, seed), true) == 11, "all, if it says nothing");
	}
	check(all.size() > 40 && totals == std::set<std::ptrdiff_t>{3, 4, 5}, "all sorts come up");
	of.mission.objectives[0].amount = {1, 0};
	of.mission.tasks[7].kind = 12;
	check(std::ranges::count(tasksThere(of.mission, 1), true) == 11, "places are no choice");
	of.mission.tasks[7].kind = kDemolish;
	{
		// What is drawn.
		World world;
		world.of.mission.tasks[1].title = 4;
		world.of.mission.tasks[2].title = 4;
		check(findable(world.of.mission) == std::set<std::uint32_t>{1, 2}, "what can be gone");
		check(gone(world.of, world.state).empty(), "all there");
		world.state.handled = {1, 2, 3};
		check(gone(world.of, world.state) == std::set<std::uint32_t>{1}, "what is picked up is gone, pictures and charges are not");
		world.state.handled.clear();
		world.state.scripts.variables.erase(102);
		check(gone(world.of, world.state) == std::set<std::uint32_t>{2}, "and what is not in the run");
		world.of.mission.tasks[2].title = 0;
		check(gone(world.of, world.state) == std::set<std::uint32_t>{2}, "with or without a title");
	}
	// Those that are not in a run have no variable.
	World w;
	w.of.mission.tasks.push_back(task(kPickUp, 105, 9, 4));
	w.of.mission.tasks[1].title = 4;
	w.of.mission.objectives[0].sets = {{1, 4}};
	w.of.mission.objectives[0].amount = {1, 0};
	w.restart();
	check(w.state.scripts.variables.contains(101) != w.state.scripts.variables.contains(105), "one of the two");
	w.state.handled = {0};
	w.state.charges = {{0, 1}};
	begin(w.of, w.state);
	check(w.state.handled.empty() && w.state.charges.empty(), "a beginning is without what was done");
}

}  // namespace

int main() {
	testRestraining();
	testFinding();
	testCharges();
	testUsing();
	testCalling();
	testDropping();
	testPhotos();
	testRuns();
	return failures == 0 ? 0 : 1;
}
