// Which sounds go with what happens in a mission.
#include <cstdio>
#include <string>

#include "apps/mission_sounds.h"

using namespace socom;
using apps::MissionSounds;
using Names = std::vector<std::uint32_t>;

namespace {

int failures = 0;

void check(bool ok, const std::string &what) {
	if (!ok) {
		std::fprintf(stderr, "FAILED: %s\n", what.c_str());
		++failures;
	}
}

formats::Command sound(std::uint32_t symbol) {
	formats::Command out;
	out.number = 0x21;
	out.operands = {0x88, symbol, 0, 0, 0, 0, 0, 0};
	return out;
}

formats::Command made(formats::Op op, std::vector<std::uint32_t> operands) {
	formats::Command out;
	out.number = static_cast<std::uint16_t>(op);
	out.operands = std::move(operands);
	return out;
}

MissionSounds sounds() {
	assets::Library::Effects effects;
	effects.weapons.effects = {{0, 600, 0x149, 11, 0},  {0, 100, 0x14A, 12, 0},    {100, 300, 0x14A, 13, 0}, {0, 600, 0x144, 14, 0},
							   {0, 1000, 0x80, 20, 500}, {0, 1000, 0x80, 21, 501}, {0, 1000, 0xC0, 22, 0}};
	effects.weapons.weapons = {{1, {0, 1, 2, 3, 4, 5, 6}}, {2, {}}};
	effects.materials = {500, 501, 502};
	formats::Program program;
	// 20 is heard at once. 21 calls 22, which calls itself; what depends on something, or is only called, is not heard.
	program.scripts = {{20, true, {0, 71, 72}, {{0, true, {sound(1), made(formats::Op::If, {}), sound(2)}}, {1, false, {sound(2)}}}},
					   {21, true, {0, 22}, {{0, true, {made(formats::Op::CallAnimation, {1u << 24})}}}},
					   {22, true, {22, 73}, {{0, true, {sound(1), sound(9), made(formats::Op::CallAnimation, {0})}}}}};
	assets::Library::Sounds about;
	about.steps = {{31, 32, 33, 34}, {41, 42, 43, 44}};
	about.reloads = {{1, 51}};
	return {about, effects, program};
}

void testWeapons() {
	const MissionSounds s = sounds();
	check(s.shot(1, true, false, 5000) == 11, "the player's, wherever it is");
	check(s.shot(1, false, false, 50) == 12 && s.shot(1, false, false, 100) == 13 && !s.shot(1, false, false, 300), "others', by how far they are");
	check(s.shot(1, false, true, 50) == 14 && s.shot(1, true, true, 50) == 14 && !s.shot(1, false, true, 700), "with a suppressor");
	check(!s.shot(2, true, false, 0) && !s.shot(9, true, false, 0), "weapons that have none");
	check(s.strike(1, 0) == Names{71}, "what is struck");
	check(!s.strike(1, 1).empty() && s.strike(1, 1).front() == 73 && s.strike(1, 1).size() <= 8, "through another script, which ends");
	check(s.strike(1, 2).empty() && s.strike(1, 99).empty() && s.strike(9, 0).empty(), "what has no sound");
	check(s.blast(1).front() == 73 && s.blast(2).empty(), "what goes off");
}

formats::CollisionPolygon floorOf(float x0, float x1, std::uint32_t material) {
	formats::CollisionPolygon out;
	out.corners = {{x0, 0, -500}, {x0, 0, 500}, {x1, 0, 500}, {x1, 0, -500}};
	out.material = material;
	return out;
}

void testMoved() {
	MissionSounds s = sounds();
	const std::vector<formats::CollisionPolygon> floor{floorOf(-500, 0, 0), floorOf(0, 500, 1)};
	const sim::Ground ground(floor);
	sim::State state;
	state.player.grounded = true;
	state.player.position = {-400, 0, 0};
	const auto walk = [&](float by, int steps) {
		Names out;
		for (int i = 0; i < steps; ++i) {
			state.player.position[0] += by;
			for (const auto &one : s.moved(ground, state, 1)) {
				out.push_back(one.name);
			}
		}
		return out;
	};
	check(walk(0, 100).empty(), "who stands is quiet");
	check(walk(1, 105) == Names(4, 31), "steps");
	state.player.stance = sim::Stance::Crouching;
	check(walk(1, 52) == Names(2, 32), "crouching");
	state.player.stance = sim::Stance::Prone;
	check(walk(1, 14).back() == 33, "crawling");
	state.player.stance = sim::Stance::Standing;
	state.player.position[0] = 100;
	check(walk(0, 1).empty() && walk(1, 60).front() == 41, "another floor, and a leap is no step");
	state.player.grounded = false;
	check(walk(1, 100).empty(), "not in the air");
	state.player.grounded = true;
	check(walk(0, 2) == Names{44}, "landing, once");
	state.player.gun.reload = 2;
	check(walk(0, 1) == Names{51} && walk(0, 5).empty(), "reloading, once");
	state.player.gun.reload = 1;
	check(walk(0, 1).empty(), "and not while it goes on");
	// Others, from where they are, if they are near and awake.
	sim::Person one;
	one.position = {50, 0, 0};
	one.asleep = false;
	state.people = {one, one, one, one};
	state.people[1].asleep = true;
	state.people[2].health = 0;
	state.people[3].position = {-450, 0, 400};
	std::size_t heard = 0;
	for (int i = 0; i < 100; ++i) {
		for (sim::Person &person : state.people) {
			person.position[2] += 1;
		}
		for (const auto &sound : s.moved(ground, state, 1)) {
			check(sound.name == 41 && sound.at == state.people[0].position, "steps of another");
			++heard;
		}
	}
	check(heard == 3, "only of one");
	s.clear();
	state.people.clear();
	state.player.gun.reload = 0;
	check(walk(0, 1).empty(), "quiet after a state is loaded");
}

}  // namespace

int main() {
	testWeapons();
	testMoved();
	if (failures == 0) {
		std::puts("sound_mission: ok");
	}
	return failures == 0 ? 0 : 1;
}
