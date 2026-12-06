// Which sounds go with what happens in a mission.
#include <cstdio>
#include <algorithm>
#include <cmath>
#include <string>

#include "apps/callouts.h"
#include "apps/mission_music.h"
#include "apps/mission_sounds.h"
#include "apps/sounds.h"
#include "formats/names.h"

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
							   {0, 1000, 0x80, 20, 500}, {0, 1000, 0x80, 21, 501}, {0, 1000, 0xC0, 22, 0}, {0, 1000, 0x200, 55, 500}};
	effects.weapons.weapons = {{1, {0, 1, 2, 3, 4, 5, 6, 7}}, {2, {}}};
	effects.materials = {500, 501, 502};
	formats::Program program;
	// 20 is heard at once. 21 calls 22, which calls itself; what depends on something, or is only called, is not heard.
	program.scripts = {{20, true, {0, 71, 72}, {{0, true, {sound(1), made(formats::Op::If, {}), sound(2)}}, {1, false, {sound(2)}}}},
					   {21, true, {0, 22}, {{0, true, {made(formats::Op::CallAnimation, {1u << 24})}}}},
					   {22, true, {22, 73}, {{0, true, {sound(1), sound(9), made(formats::Op::CallAnimation, {0})}}}}};
	assets::Library::Sounds about;
	about.steps = {{31, 32, 33, 34}, {41, 42, 43, 44}};
	about.reloads = {{1, 51}};
	about.voices[81].sounds[formats::Voice::kDeath] = 61;
	about.player = 81;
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
	check(walk(1, 105) == Names(5, 31), "steps, every 0.3 s");
	state.player.stance = sim::Stance::Crouching;
	check(walk(0, 1).empty() && walk(1, 52) == Names(2, 32), "crouching, as often");
	state.player.stance = sim::Stance::Prone;
	check(walk(0, 1).empty() && walk(1, 46).empty() && walk(1, 1) == Names{33}, "crawling, every 0.78 s");
	state.player.stance = sim::Stance::Standing;
	state.player.position[0] = 100;
	check(walk(0, 1).empty() && walk(1, 60).front() == 41, "another floor, and a leap is no step");
	state.player.grounded = false;
	check(walk(1, 100).empty(), "not in the air");
	state.player.grounded = true;
	check(walk(0, 2) == Names{44}, "landing, once");
	state.player.grounded = false;
	(void)walk(0, 1);
	state.player.grounded = true;
	state.player.health = 0.5f;
	const Names hurt = walk(0, 1);
	check(hurt.size() == 2 && hurt[0] == formats::nameHash(".BONE_BRK_1"), "a landing that hurts is heard as bones");
	state.player.health = 1;
	(void)walk(0, 1);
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
	check(heard == 5, "only of one, every 0.3 s");
	s.clear();
	state.people.clear();
	state.player.gun.reload = 0;
	check(walk(0, 1).empty(), "quiet after a state is loaded");
}

void testHurt() {
	MissionSounds s = sounds();
	const std::vector<formats::CollisionPolygon> floor{floorOf(-500, 0, 0), floorOf(0, 500, 1)};
	const sim::Ground ground(floor);
	const std::array<std::uint32_t, 2> thrown{1, 2};
	sim::State state;
	state.player.grounded = true;
	state.player.position = {-100, 0, 0};
	sim::Person one;
	one.type = 82;
	one.position = {-50, 0, 0};
	one.asleep = false;
	state.people = {one, one};
	const auto heard = [&] {
		Names out;
		for (const auto &sound : s.moved(ground, state, 1, thrown)) {
			out.push_back(sound.name);
		}
		return out;
	};
	check(heard().empty(), "nobody is hurt at the beginning");
	state.player.health = 0.5f;
	check(heard() == Names{0x4EDC31B0} && heard().empty(), "the player is hit, once");
	state.player.health = 0.8f;
	check(heard().empty(), "and helped");
	state.player.throwing = 0.1f;
	check(heard() == Names{formats::nameHash(".GREN_PIN_PULL1")} && heard().empty(), "a throw begins");
	state.player.throwing = 0;
	state.thrown = {{0, {-100, 3, 0}, {1, -20, 0}, 3}};
	check(heard() == Names{formats::nameHash(".THROW_OBJECT")}, "thrown");
	state.thrown[0].velocity[1] = 10;
	check(heard() == Names{55}, "bounces on what it has a sound for");
	state.thrown[0].velocity[1] = -5;
	check(heard().empty(), "falls");
	state.thrown[0].position[0] = 100;
	state.thrown[0].velocity[1] = 5;
	check(heard().empty(), "and on what it has none for");
	state.thrown.push_back({sim::kFired, {}, {1, 2, 3}, 3});
	check(heard().empty(), "what is fired is not thrown");
	state.thrown.pop_back();
	(void)heard();
	state.thrown[0].sort = 9;
	state.thrown[0].velocity[1] = -5;
	(void)heard();
	state.thrown[0].velocity[1] = 5;
	check(heard().empty(), "of a sort that is not there");
	state.thrown.clear();
	check(heard().empty(), "gone");
	state.player.acting = sim::Act::Charge;
	check(heard() == Names{formats::nameHash(".PLACE_CHARGE")} && heard().empty(), "plants, once");
	state.player.health = 0;
	check(heard() == Names{61}, "the player dies");
	state.player.health = 1;
	s.clear();
	state.people[0].health = 0;
	check(heard().empty(), "not what was before a state is loaded");
}

// Those of the player's side have the type 1 here and the others 2; what they say is 100 or 200 and what happens.
void testCallouts() {
	using formats::Voice;
	std::map<std::uint32_t, Voice> voices;
	for (std::uint32_t i = 0; i < 86; ++i) {
		voices[1].sounds[i] = 100 + i;
		voices[2].sounds[i] = 200 + i;
	}
	apps::Callouts s(voices);
	const sim::Ground ground(std::vector<formats::CollisionPolygon>{});
	constexpr std::uint32_t kMate = 7;
	sim::State state;
	sim::Person mate;
	mate.name = kMate;
	mate.type = 1;
	mate.side = sim::kMateSide;
	mate.position = {0, 0, 10};
	mate.yaw = 3;  // looks away from where the others will be
	mate.asleep = false;
	sim::Person other;
	other.type = 2;
	other.group = 3;
	other.asleep = false;
	other.position = {0, 0, 900};
	sim::Person silent = other;
	silent.type = 99;
	silent.group = 4;
	state.people = {mate, other, other, silent};
	const auto heard = [&] {
		Names out;
		for (const auto &one : s.heard(ground, state, kMate)) {
			out.push_back(one.name);
		}
		return out;
	};
	const auto wait = [&](float seconds) {
		Names out;
		for (int i = 0; i < static_cast<int>(seconds * 60); ++i) {
			const Names now = heard();
			out.insert(out.end(), now.begin(), now.end());
		}
		return out;
	};
	const auto hurt = [&](std::size_t i, float by) { state.people[i].health -= by; };
	check(wait(1).empty(), "nothing happens");
	hurt(1, 0.1f);
	check(heard() == Names{200 + Voice::kHurt}, "someone is hurt");
	hurt(2, 0.1f);
	check(heard().empty(), "not two at once");
	(void)wait(1.5f);
	state.people[2].parts[0] = 5;
	(void)heard();
	state.people[2].parts[0] = 3;
	check(heard() == Names{200 + Voice::kHurt}, "a while later, and in a limb");
	(void)wait(1.5f);
	hurt(3, 0.1f);
	check(heard().empty(), "who has no voice");
	// The one that notices first tells of it for all of the group.
	state.people[1].mind.alarmed = true;
	check(heard() == Names{200 + Voice::kContact}, "contact");
	state.people[2].mind.alarmed = true;
	check(wait(30).empty(), "not again by the same group");
	// Chance is one in four, and no more than once in ten seconds.
	std::size_t told = 0;
	for (int i = 0; i < 40; ++i) {
		state.people[1].mind.alarmed = false;
		for (const std::uint32_t name : wait(11)) {
			told += name == 200 + Voice::kCalm ? 1 : 1000;
		}
		state.people[1].mind.startled = 1;
		for (const std::uint32_t name : wait(11)) {
			told += name == 200 + Voice::kHears ? 1 : 1000;
		}
		state.people[1].mind.startled = 0;
		state.people[1].mind.alarmed = true;
		told += wait(1).size() * 1000;
	}
	check(told > 5 && told < 40, "forgetting and hearing, sometimes: " + std::to_string(told));
	// The teammate.
	state.shots = {{{}, {}, sim::kNobody, 0}};
	check(heard() == Names{100 + Voice::kFires} && wait(40).empty() && wait(10) == Names{100 + Voice::kFires}, "fires, and tells so now and then");
	state.shots.clear();
	state.people[1].health = 0;
	check(heard() == (Names{200 + Voice::kDeath, 100 + Voice::kTargetDown}), "one is killed");
	state.people[0].health = 0;
	check(heard().empty(), "a death soon after another is not heard");
	state.people[1].health = 0.75f;
	check(heard() == Names{200 + Voice::kHealed}, "who is healed says so");
	state.people[1].health = 0;
	(void)wait(200);
	check(!s.ordered(state, kMate, sim::Order::MoveTo), "who is dead answers nothing");
	state.people[0].health = 1;
	const auto answer = s.ordered(state, kMate, sim::Order::MoveTo);
	check(answer && answer->name == 100 + Voice::kReplyMove && answer->at == mate.position, "goes there");
	check(s.ordered(state, kMate, sim::Order::Cover).has_value() && !s.ordered(state, kMate, sim::Order::HoldFire) && !s.ordered(state, 0, sim::Order::MoveTo), "other orders, and nobody");
	check(wait(1) == Names{100 + Voice::kHealed}, "the teammate too, back on their feet");
	state.player.acting = sim::Act::Restrain;
	state.player.actingOn = 1;
	check(wait(1) == Names{200 + Voice::kRestrained} && wait(5).empty(), "who is restrained says so, once");
	state.player.acting = sim::Act::None;
	// Sent somewhere, there.
	state.people[0].mind.sent = true;
	state.people[0].mind.place = {500, 500};
	check(wait(1).empty(), "on the way");
	state.people[0].mind.sent = false;
	check(wait(1).empty(), "taken elsewhere, nothing");
	state.people[0].mind.sent = true;
	state.people[0].mind.place = {state.people[0].position[0] + 5, state.people[0].position[2]};
	check(wait(1).empty(), "on the way again");
	state.people[0].mind.sent = false;
	check(wait(1) == Names{100 + Voice::kArrived}, "and there");
	// Those that come into view are told of once for a group, by where they are from the player.
	for (int part = 0; part < 8; ++part) {
		s.clear();
		const float angle = static_cast<float>(part) * 0.785398f;
		state.people[0].yaw = std::atan2(std::sin(angle), -std::cos(angle));
		state.people = {state.people[0], other, other};
		state.people[0].position = {};
		state.people[1].position = state.people[2].position = {100 * std::sin(angle), 0, -100 * std::cos(angle)};
		check(wait(1) == Names{static_cast<std::uint32_t>(100 + Voice::kSighted + static_cast<std::size_t>(part))}, "in direction " + std::to_string(part));
	}
	s.clear();
	state.people[0].health = 0;
	check(wait(1).empty(), "not by who is dead");
	state.people.clear();
	check(wait(1).empty(), "nobody is there");
}

// A track, then silence; silence, then a track; and what has none.
void testAmbience() {
	// Three floors side by side: of record 1, of none, of record 2.
	std::vector<formats::CollisionPolygon> floors = {floorOf(-300, -100, 0), floorOf(-100, 100, 0), floorOf(100, 300, 0)};
	floors[0].ambience = 1;
	floors[2].ambience = 2;
	const sim::Ground ground(floors);
	assets::Library::Sounds about;
	about.ambience = {0, 701, 702};
	MissionSounds s(about, {}, {});
	sim::State state;
	const auto at = [&](float x) {
		state.player.position = {x, 0, 0};
		return s.ambience(ground, state);
	};
	using Change = MissionSounds::Change;
	check(at(-200) == Change{0, 701} && at(-150) == Change{}, "the loop of the floor, once");
	check(at(0) == Change{}, "a floor of none keeps it");
	check(at(200) == Change{701, 702}, "another ends it");
	check(at(1000) == Change{}, "nor does nothing under the feet");
	s.clear();
	check(at(200) == Change{0, 702}, "begun again after loading");
	about.ambience = {};
	MissionSounds none(about, {}, {});
	state.player.position = {200, 0, 0};
	check(none.ambience(ground, state) == Change{}, "without a palette, nothing");
}

void testMusic() {
	using Sequence = apps::MissionMusic::Sequence;
	apps::MissionMusic m({Sequence{{0, 16}, {1, 0}}, Sequence{{0, 16}, {2, 0}}, Sequence{}, Sequence{{0, 5}}}, {Sequence{{3, 0}, {0, 30}}});
	float left = 0;  // of what plays, which lasts 10 s
	const auto run = [&](float seconds, bool fight, bool &faded) {
		std::vector<std::pair<int, std::uint32_t>> out;
		for (int i = 0; i < static_cast<int>(seconds * 60); ++i) {
			left -= 1.0F / 60;
			const auto asked = m.step(fight, left > 0, 1.0F / 60);
			faded = faded || asked.fade;
			if (asked.fade) {
				left = 0;
			}
			if (asked.begin != 0) {
				left = 10;
				out.emplace_back(static_cast<int>(static_cast<float>(i) / 60), asked.begin);
			}
		}
		return out;
	};
	bool faded = false;
	const auto calm = run(400, false, faded);
	std::size_t same = 0;
	bool timed = !calm.empty() && calm.front().first == 16;
	for (std::size_t i = 1; i < calm.size(); ++i) {
		same += calm[i].second == calm[i - 1].second ? 1U : 0U;
		timed = timed && std::abs(calm[i].first - calm[i - 1].first - 26) <= 1;
	}
	check(timed && calm.size() > 12 && !faded, "after silence, again and again");
	check(2 * same < calm.size() && std::ranges::any_of(calm, [](const auto &one) { return one.second == 1; }) && std::ranges::any_of(calm, [](const auto &one) { return one.second == 2; }), "mostly the other");
	left = 5;
	const auto fight = run(100, true, faded);
	check(faded && fight.size() == 3 && fight[0] == std::pair{0, 3U} && std::abs(fight[1].first - 40) <= 1, "in a fight, at once and then after silence");
	faded = false;
	left = 5;
	check(run(10, false, faded).empty() && faded, "over, and quiet again");
	m.clear();
	check(run(17, false, faded).size() == 1, "as from the start");
	// A fight: three who fight, or two and one more who noticed, or nine who did; it goes on while one fights, and 10 s after.
	apps::Danger danger;
	const auto seconds = [&](float how, std::uint32_t fighting, std::uint32_t alert) {
		bool on = false;
		for (int i = 0; i < static_cast<int>(how * 60); ++i) {
			on = danger.step(fighting, alert, 1.0F / 60);
		}
		return on;
	};
	check(!seconds(5, 2, 0) && !seconds(5, 0, 8) && seconds(0.1F, 2, 1), "a fight begins");
	check(seconds(30, 1, 0) && seconds(9.9F, 0, 8), "and goes on");
	check(!seconds(0.2F, 0, 8), "10 s after");
	check(!seconds(5, 1, 4) && seconds(0.1F, 0, 9) && seconds(9.9F, 0, 0) && !seconds(0.2F, 0, 0), "nine who noticed");
	(void)seconds(0.1F, 3, 0);
	danger.clear();
	check(!seconds(0.1F, 1, 0), "as from the start");
	apps::MissionMusic none({}, {});
	check(none.step(false, false, 1).begin == 0 && none.step(true, false, 1).begin == 0 && none.step(false, true, 1).fade, "without any");
}

}  // namespace

// The people's bank is the chosen teammate's file.
void testTeammateBank() {
	check(apps::bankFile("P1A_CHAR", 0) == "P1A_L" && apps::bankFile("P1A_CHAR", 1) == "P1A_W" && apps::bankFile("P1A_CHAR", 2) == "P1A_B",
		  "Lonestar, Wraith and Bronco each say their own lines");
	check(apps::bankFile("P1A_CHAR", 3) == "P1A_CHAR" && apps::bankFile("FX_A2", 0) == "FX_A2", "other banks, and a teammate not known, are as named");
}

int main() {
	testTeammateBank();
	testWeapons();
	testMoved();
	testHurt();
	testCallouts();
	testAmbience();
	testMusic();
	if (failures == 0) {
		std::puts("sound_mission: ok");
	}
	return failures == 0 ? 0 : 1;
}
