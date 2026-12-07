#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdio>
#include <string>

#include "apps/character.h"
#include "apps/chase.h"
#include "apps/clip_numbers.h"
#include "apps/crowd.h"
#include "apps/hud_view.h"
#include "apps/overlay.h"
#include "apps/scenes.h"
#include "assets/library.h"
#include "sim/rules.h"

using namespace socom;
using apps::Character;
using apps::Chase;

namespace {

int failures = 0;
const sim::Rules kPlayRules = sim::rules::all();

void check(bool ok, const std::string &what) {
	if (!ok) {
		std::fprintf(stderr, "FAILED: %s\n", what.c_str());
		++failures;
	}
}

bool close(float a, float b, float by = 1e-2f) { return std::abs(a - b) < by; }

void testSidekick() {
	// The team screen's choice is the teammate: Lonestar 0, Wraith 1, Bronco 2 are the second to the fourth character.
	using assets::Library;
	check(Library::mate(0, 4) == 1 && Library::mate(1, 4) == 2 && Library::mate(2, 4) == 3, "the chosen teammate");
	check(Library::mate(Library::kSidekick, 6) == 2, "Wraith without a choice");
	check(!Library::mate(3, 6) && !Library::mate(0, 3), "no such teammate");
	check(Library::mate(0, 4, 0) == 1 && Library::mate(2, 2, 0) == 1, "no choice: the game's mate, whatever gv_Sidekick says");
	check(!Library::mate(0, 1, 0), "no choice and no mate");
	check(Library::mate(1, 3, 2) == 2 && !Library::mate(2, 3, 2), "two to choose from");
}

void testOffer() {
	sim::Story story;
	story.usables = {{1, 11, 0}, {2, 12, 2, 0, 0, 0, true, 77}, {3, 13, 7}, {4, 14, 15}};
	story.mission.tasks.resize(3);
	story.mission.tasks[0].node = 2;
	story.mission.tasks[1].node = 99;
	sim::State state;
	using sim::Act;
	const auto text = [&](Act act, std::uint32_t which) { return apps::offerText(story, state, {act, which}); };
	check(text(Act::None, 0) == 0 && text(Act::Photo, 0) == 0, "nothing");
	check(text(Act::Restrain, 5) == 0x5D720EE2 && text(Act::Charge, 0) == 0x3589549D, "people and charges");
	check(text(Act::Use, 0) == 0x60F4D031, "a door that is shut");
	state.scripts.set(11, 1);
	check(text(Act::Use, 0) == 0xE771543F, "and open");
	check(text(Act::Use, 1) == 77 && text(Act::Use, 2) == 0x2C9FEE67, "by the record, or by how it is used");
	check(text(Act::Use, 3) == 0 && text(Act::Use, 4) == 0, "ways without words, and what is not there");
	check(text(Act::Intel, 0) == 77 && text(Act::Intel, 1) == 0 && text(Act::Intel, 3) == 0, "a task's object, if it has one");
}

void testObjectivePlace() {
	sim::Story story;
	story.mission.tasks.resize(3);
	for (std::uint32_t i = 0; i < 3; ++i) {
		story.mission.tasks[i].node = 100 + i;
		story.mission.tasks[i].variable = 200 + i;
		story.mission.tasks[i].kind = 7;
	}
	story.mission.objectives.resize(1);
	story.mission.objectives[0].sets = {{0, 1}, {2}};
	story.places[101] = {10, 1, 20};
	story.places[102] = {30, 1, 40};
	sim::State state;
	formats::ObjectiveText text;
	const auto place = [&] { return apps::objectivePlace(story, state, 0, text); };
	using Place = std::array<float, 2>;
	check(!place(), "nothing of it is in the run");
	state.scripts.set(200, 0);
	check(!place(), "nor in the level");
	state.scripts.set(201, 0);
	state.scripts.set(202, 0);
	check(place() == Place{10, 20}, "a thing");
	state.scripts.set(201, 1);
	check(place() == Place{30, 40}, "then one of another set");
	state.scripts.set(202, 1);
	check(!place(), "all are done");
	text.areas = {1};
	text.at = {5, 6};
	check(place() == Place{5, 6}, "what the record says, where it has an area");
	check(!apps::objectivePlace(story, state, 9, {}), "one that is not there");
}

void testTumbling() {
	sim::Thrown one;
	one.left = sim::rules::kFuse;
	one.velocity = {0, 5, 40};
	check(apps::tumbled(one) == formats::node::kIdentity, "as it left the hand");
	one.left -= 0.1f;
	const auto turned = apps::tumbled(one);
	// Its top goes the way that it does.
	check(turned[6] > 0.9f && std::abs(turned[4]) < 1e-5f && std::abs(turned[0] - 1) < 1e-5f, "over, the way it goes");
	one.velocity = {0, 0, 0};
	check(apps::tumbled(one) == formats::node::kIdentity, "not at rest");
	one.velocity = {0, 0, 400};
	const auto ahead = apps::pointed(one);
	check(std::abs(ahead[2] - 1) < 1e-5f && std::abs(ahead[5] - 1) < 1e-5f, "a round points the way it goes");
	one.velocity = {0, 300, 0};
	check(apps::pointed(one) == formats::node::kIdentity, "or as it is, straight up");
}

// Where weapons are worn: the first in the hands, or the second, or a launcher, with the first at the back; sidearms at the side.
void testWorn() {
	using assets::Worn;
	const std::array<std::uint32_t, 5> names{10, 20, 0, 30, 40};
	const std::array<std::uint8_t, 5> side{0, 1, 0, 0, 1};
	using Ws = std::vector<Worn>;
	check(assets::wornWeapons(names, side, false, 0) == Ws{Worn::Hands, Worn::Side, Worn::Not, Worn::Not, Worn::Side}, "the first in the hands");
	check(assets::wornWeapons(names, side, true, 0) == Ws{Worn::Back, Worn::Hands, Worn::Not, Worn::Not, Worn::Side}, "the second, the first at the back");
	check(assets::wornWeapons(names, side, false, 30) == Ws{Worn::Back, Worn::Side, Worn::Not, Worn::Hands, Worn::Side}, "a launcher");
	check(assets::wornWeapons(names, side, false, 99) == Ws{Worn::Back, Worn::Side, Worn::Not, Worn::Not, Worn::Side}, "nothing named so");
	check(assets::wornWeapons({}, {}, true, 0).empty(), "none at all");
}

// Fireteam Bravo 2's numbers of the clips, by sim::Clip, as its disc has them: docs/re/animations.md.
constexpr sim::ClipNumbers kFtb2{{0, 4, 5, 12, 44, 42, 40, 9, 34, 38, 37, 36, 81, 83, 84, 85, 7, 221, 82, 73, 74, 79, 129, 128, 136, 137, 138, 139,
	142, 157, 158, 191, 135, 140, 143, 170, 223, 222, 410, 175, 176, 374, 375, 376, 377, 367, 370, 371, 372, 384, 368, 383, 388, 394, 398, 399,
	122, 123, 124, 125, 126, 127, 266, 323, 302, 303, 304, 292, 270, 213, 326, 202, 35, 39, 0}};
static_assert(std::ranges::count(kFtb2.numbers, 0) == 2, "one for each clip but None and the teammate's death, which FTB2 lacks");

void testClipNumbers() {
	formats::Animations animations;
	const auto clip = [](sim::Clip which, std::uint32_t number, bool ofBlend) {
		formats::Clip out;
		out.hash = sim::nameOf(which);
		out.number = number;
		out.ofBlend = ofBlend;
		return out;
	};
	animations.clips = {clip(sim::Clip::Back, 90, true), clip(sim::Clip::Still, 4, false), clip(sim::Clip::Still, 7, false), clip(sim::Clip::Back, 43, false)};
	animations.blends = {{sim::nameOf(sim::Clip::Forward), 11, {}}};
	const apps::ClipsFound found = apps::clipNumbers(animations);
	check(found.numbers[sim::Clip::Still] == 4, "a clip by its name, the first with it");
	check(found.numbers[sim::Clip::Forward] == 11, "a blend by its name");
	check(found.numbers[sim::Clip::Back] == 43, "not one that is only part of a blend");
	check(found.numbers[sim::Clip::Help] == 0 && std::ranges::contains(found.missing, sim::Clip::Help) && found.missing.size() == sim::kClips - 4, "none of a name the disc lacks");
	// The player of a disc without the clip of helping up goes on with what it played.
	sim::ClipNumbers lacking = kFtb2;
	lacking.numbers[static_cast<std::size_t>(sim::Clip::Help)] = 0;
	sim::Player player;
	player.acting = sim::Act::Heal;
	check(Character::choose(player, {}, lacking).number == 0, "helping up, on a disc without its clip");
	sim::ClipNumbers other = kFtb2;
	other.numbers[static_cast<std::size_t>(sim::Clip::Still)] = 4;
	player = {};
	check(Character::choose(player, {}, other).number == 4, "the disc's number");
}

void testOfKind() {
	constexpr std::uint32_t kSeal = 0x51, kGuard = 0x52, kCivilian = 0x53;
	formats::AnimationSet set;
	set.kinds = {kGuard, kSeal, kCivilian};
	set.records = {{4, {{0, {{4, 0.5F}, {5, 0.5F}}}}}, {315, {}}, {12, {}}, {309, {}}, {7, {}}, {12, {}}};
	set.uses = {{{1, 10}, 0}, {{2, 10}, 1}, {{1, 11}, 2}, {{2, 11}, 3}, {{1, 12}, 4}, {{0, 20}, 5}};
	const sim::ClipNumbers civilian = apps::ofKind(kFtb2, set, kCivilian);
	check(civilian[sim::Clip::Still] == 315 && civilian[sim::Clip::FirstStill] == 315, "a civilian stands still as its kind does, of a clip among the styles too");
	check(civilian[sim::Clip::Forward] == 309, "and walks so");
	check(civilian[sim::Clip::Raised] == 7 && civilian[sim::Clip::Back] == 44, "the named clip where the kind has nothing of its own");
	check(apps::ofKind(kFtb2, set, kSeal) == kFtb2, "the kind whose clips the names are plays them");
	check(apps::ofKind(kFtb2, set, 0) == kFtb2 && apps::ofKind(kFtb2, set, 0x99) == kFtb2, "no kind, or one the disc lacks, plays the named clips");
	set.uses.erase({1, 11});
	check(apps::ofKind(kFtb2, set, kCivilian)[sim::Clip::Forward] == 12, "an action of the other kind alone changes nothing");
	set.uses[{2, 12}] = 99;
	check(apps::ofKind(kFtb2, set, kCivilian)[sim::Clip::Raised] == 7, "a use of no record is skipped");
	// A game whose people stand still by another action than the named clips' (sim::Rules::stills).
	constexpr std::uint32_t kStands = 0xA10, kWaits = 0xA20;
	set.actions = {{kStands, 10}, {kWaits, 30}};
	set.records.push_back({6, {}});
	set.records.push_back({66, {}});
	set.uses[{1, 30}] = 6;
	set.uses[{0, 30}] = 7;
	const sim::ClipNumbers guard = apps::ofKind(kFtb2, set, kGuard, kWaits);
	check(guard[sim::Clip::Still] == 66 && guard[sim::Clip::FirstStill] == 66 && guard[sim::Clip::Raised] == 7, "a guard stands still by the game's action");
	check(apps::ofKind(kFtb2, set, kSeal, kStands) == kFtb2, "an action that the kind plays so already changes nothing, of a clip among its styles too");
	check(apps::ofKind(kFtb2, set, kCivilian, 0xBAD) == apps::ofKind(kFtb2, set, kCivilian) && apps::ofKind(kFtb2, set, kCivilian, kWaits) == apps::ofKind(kFtb2, set, kCivilian),
		  "an action the disc or the kind lacks changes nothing");
}

void testOver() {
	sim::Player player;
	const auto over = [&](float right, float back) { return Character::chooseOver(player, {right, back}, kFtb2); };
	check(over(0, -30) == 0, "nothing over going");
	player.gun.reload = 1;
	check(over(0, -30) == 135 && over(9, 0) == 135 && over(0, 0) == 0, "reloading while going");
	check(Character::choose(player, {0, -30}, kFtb2).number == 12, "over what is played anyway");
	player.second = true;
	check(over(0, -30) == 140, "of the second weapon");
	player.gun.reload = 0;
	player.threw = 1;
	check(over(0, -30) == 143, "throwing");
	player.threw = 0;
	check(Character::choose(player, {0, 0}, kFtb2).number == 5, "standing still, as the game settles after a rise or a walk");
	bool begun = false;
	check(Character::first(Character::choose(player, {0, 0}, kFtb2), begun, kFtb2).number == 4 && !begun, "but 4 as a mission begins");
	check(Character::first(Character::choose(player, {0, -30}, kFtb2), begun, kFtb2).number == 12 && Character::first(Character::choose(player, {0, 0}, kFtb2), begun, kFtb2).number == 5, "until anything else is done");
	player.gun.ready = 1;
	check(Character::choose(player, {0, 0}, kFtb2).number == 7 && Character::choose(player, {0, -30}, kFtb2).number == 12, "with the weapon up after a shot");
	player.stance = sim::Stance::Crouching;
	check(Character::choose(player, {0, 0}, kFtb2).number == 221, "crouching");
	player.stance = sim::Stance::Prone;
	check(Character::choose(player, {0, 0}, kFtb2).number == 82, "lying");
	player.stance = sim::Stance::Standing;
	player.gun.ready = 0;
	player.threw = 1;
	player.hands = sim::Hands::Launcher;
	check(Character::choose(player, {0, 0}, kFtb2).number != 175 && Character::choose(player, {0, 0}, kFtb2).number != 176, "standing with a launcher is the rifle's");
	player.stance = sim::Stance::Crouching;
	check(Character::choose(player, {0, 0}, kFtb2).number == 175 && Character::choose(player, {0, -30}, kFtb2).number != 175, "a launcher held crouching, still");
	player.stance = sim::Stance::Prone;
	check(Character::choose(player, {0, 0}, kFtb2).number == 176, "and lying");
	player.stance = sim::Stance::Standing;
	player.hands = sim::Hands::First;
	player.flinch = sim::Clip::BlownBack;
	check(over(0, -30) == 0 && Character::choose(player, {0, -30}, kFtb2).number == 125, "knocked down");
	player.flinch = sim::Clip::None;
	player.threw = 0;
	player.swap = 1;
	check(over(0, -30) == 170, "changing weapons");
	player.stance = sim::Stance::Crouching;
	check(over(0, -30) == 170, "crouching too");
	player.change = 0.1f;
	check(over(0, -30) == 0, "not while the stance changes");
	player.change = 0;
	player.stance = sim::Stance::Prone;
	check(over(0, -30) == 0, "nor crawling");
	player.stance = sim::Stance::Standing;
	player.health = 0;
	check(over(0, -30) == 0, "nor dead");
}

void testChoose() {
	sim::Player player;
	const auto number = [&](float right, float back) { return Character::choose(player, {right, back}, kFtb2).number; };
	check(number(0, 0) == 5 && number(0, -60) == 12 && number(0, 30) == 44 && number(60, 0) == 42 && number(-60, 0) == 40, "standing");
	check(number(50, -20) == 42 && number(20, -50) == 12 && number(36, 36) == 42, "both ways");
	check(!Character::choose(player, {0, 30}, kFtb2).backwards, "backing is not a clip backwards");
	player.acting = sim::Act::Strike;
	check(number(0, 0) == 223 && number(0, -30) == 223, "a blow, whatever else");
	player.acting = sim::Act::Stab;
	check(number(0, 0) == 222, "and a stab");
	player.acting = sim::Act::Heal;
	check(number(0, 0) == 410, "and helping up");
	player.acting = sim::Act::None;
	player.backing = true;
	check(number(36, 36) == 44 && number(50, 20) == 44 && number(50, -20) == 42, "backing, as the simulation says");
	player.stance = sim::Stance::Crouching;
	check(number(0, 0) == 9 && number(0, -60) == 34 && number(0, 30) == 38 && number(60, 0) == 37 && number(-60, 0) == 36, "crouching");
	player.stance = sim::Stance::Prone;
	check(number(0, 0) == 81 && number(0, -60) == 83 && number(0, 30) == 83 && number(5, 0) == 84 && number(-5, 0) == 85, "prone");
	check(Character::choose(player, {0, 9}, kFtb2).backwards && !Character::choose(player, {0, -9}, kFtb2).backwards && !Character::choose(player, {5, 0}, kFtb2).backwards, "crawling back is backwards");
	for (const auto &[stance, change, backwards] : {std::tuple{sim::Stance::Standing, 73u, false}, std::tuple{sim::Stance::Crouching, 74u, false}, std::tuple{sim::Stance::Prone, 79u, true}}) {
		player.stance = stance;
		player.change = 0.1f;
		check(Character::choose(player, {}, kFtb2) == Character::Choice{change, backwards, 0}, "a change of stance");
	}
	player = {};
	player.health = 0;
	check(number(0, -30) == 81 && number(0, 0) == 81, "dead");
	// What is done standing still, and not going.
	const auto all = [&](const auto &change) {
		std::vector<std::uint32_t> out;
		for (const sim::Stance stance : {sim::Stance::Standing, sim::Stance::Crouching, sim::Stance::Prone}) {
			player = {};
			player.stance = stance;
			change();
			out.push_back(number(0, 0));
			check(number(0, -30) == (stance == sim::Stance::Standing ? 12u : stance == sim::Stance::Crouching ? 34u : 83u), "not while going");
		}
		return out;
	};
	check(all([&] { player.gun.reload = 1; }) == std::vector<std::uint32_t>{129, 128, 136}, "reloading");
	check(all([&] { player.gun.reload = 1; player.second = true; }) == std::vector<std::uint32_t>{137, 138, 139}, "the second weapon");
	check(all([&] { player.threw = 1; player.swap = 1; }) == std::vector<std::uint32_t>{142, 157, 158}, "throwing");
	check(all([&] { player.swap = 1; }) == std::vector<std::uint32_t>{5, 191, 81}, "changing weapons");
	player = {};
	const float ahead = Character::choose(player, {0, -60}, kFtb2).fade;
	player.velocity = {0, 20};
	check(Character::choose(player, {0, -60}, kFtb2).fade == convert::kFadeBack && ahead == convert::kFade && Character::choose(player, {0, 30}, kFtb2).fade == convert::kFadeBack, "fades");
}

// Three vertices of two bones, whose weights add up to 128, 127 and 120.
assets::Asset makeWeighted() {
	assets::Piece piece;
	const auto put = [&](std::uint32_t value) {
		for (unsigned i = 0; i < 4; ++i) {
			piece.object.push_back(static_cast<std::byte>(value >> (8 * i)));
		}
	};
	const std::array<std::array<std::uint32_t, 2>, 3> weights{{{64, 64}, {64, 63}, {100, 20}}};
	const std::array<std::array<float, 3>, 3> positions{{{0, 10, 0}, {1, 12, -2}, {-3, 8, 1}}};
	for (std::size_t i = 0; i < 3; ++i) {
		put(weights[i][0] | weights[i][1] << 8);
		for (const float value : positions[i]) {
			put(std::bit_cast<std::uint32_t>(value));
		}
	}
	formats::DrawList list;
	list.format = {.bits = 1u << 9, .stride = 16, .position = 4, .weights = 2};
	list.count = 3;
	list.draws = {{3, 3}};
	list.bones = {0, 1};
	piece.mesh.lists = {list};
	piece.mesh.materials.resize(1);
	piece.skeleton.emplace();  // without one, bones are not used
	assets::Asset asset;
	asset.pieces.push_back(std::move(piece));
	return asset;
}

// What the card makes of a palette.
std::vector<sim::Vector> placed(const assets::Asset &asset, const Character::Posed &model) {
	const auto vertices = assets::unposed(asset);
	check(vertices.has_value(), "put together on the card");
	std::vector<sim::Vector> out;
	for (const convert::Unposed &v : vertices ? *vertices : std::vector<convert::Unposed>{}) {
		sim::Vector sum = model.at;
		for (std::size_t k = 0; k < v.weights.size(); ++k) {
			check(v.bones[k] < model.palette.size(), "a matrix of the palette");
			const convert::Matrix &m = v.bones[k] < model.palette.size() ? model.palette[v.bones[k]] : formats::node::kIdentity;
			for (std::size_t axis = 0; axis < 3; ++axis) {
				sum[axis] += v.weights[k] * (v.position[0] * m[axis] + v.position[1] * m[4 + axis] + v.position[2] * m[8 + axis] + m[12 + axis]);
			}
		}
		out.push_back(sum);
	}
	return out;
}

// The same as a model that is posed at once.
void testPalette(const assets::Asset &asset, const std::vector<std::vector<convert::Matrix>> &bones, const std::vector<convert::Matrix> &places) {
	const convert::Model posed = assets::posed(asset, bones, places);
	const auto vertices = placed(asset, {assets::palette(asset, bones, places), {}});
	check(vertices.size() == posed.vertices.size(), "as many vertices");
	for (std::size_t i = 0; i < std::min(vertices.size(), posed.vertices.size()); ++i) {
		for (std::size_t axis = 0; axis < 3; ++axis) {
			check(close(vertices[i][axis], posed.vertices[i].position[axis], 1e-4f), "the same place");
		}
	}
}

void testStanding() {
	const assets::Asset asset = makeWeighted();
	const std::vector<std::vector<convert::Matrix>> bones{{formats::node::kIdentity, formats::node::kIdentity}};
	const std::array<float, 3> far{-279.2f, -23.9f, 300};
	for (const float yaw : {0.0f, 0.8f, 1.5707963f, 3.0f, 4.7f}) {
		sim::Player player;
		player.yaw = yaw;
		const auto here = placed(asset, Character::standing(asset, bones, player));
		player.position = far;
		const auto there = placed(asset, Character::standing(asset, bones, player));
		check(here.size() == 3 && there.size() == 3, "all vertices");
		for (std::size_t v = 0; v < 3 && v < there.size(); ++v) {
			for (std::size_t axis = 0; axis < 3; ++axis) {
				check(close(there[v][axis], here[v][axis] + far[axis]), "keeps its shape wherever it is");
			}
		}
	}
	// It looks along -z in its own space, so a player who looks along +z has it turned about, and one along +x a quarter.
	sim::Player player;
	const auto turned = placed(asset, Character::standing(asset, bones, player));
	const float share = 127.0f / 128;
	const auto &at = turned[1];
	check(close(at[0], -share) && close(at[1], 12 * share) && close(at[2], 2 * share), "along +z");
	player.yaw = 1.5707963f;
	const auto aside = placed(asset, Character::standing(asset, bones, player))[1];
	check(close(aside[0], 2 * share) && close(aside[1], 12 * share) && close(aside[2], share), "along +x");
	convert::Matrix shifted = formats::node::kIdentity, flipped = formats::node::kIdentity;
	shifted[12] = 5;
	flipped[0] = -1;
	testPalette(asset, {{shifted, flipped}}, {});
	testPalette(asset, {{shifted}}, {});
}

// A skeleton of two nodes and a bone, and pieces on the bone: one worn, one held.
void testCarried() {
	assets::Asset asset = makeWeighted();
	const auto at = [](float x, float y, float z) {
		convert::Matrix m = formats::node::kIdentity;
		m[12] = x, m[13] = y, m[14] = z;
		return m;
	};
	asset.pieces.front().skeleton->nodes = {{1, 0, formats::node::kIdentity, std::nullopt}, {2, 0, at(0, 1, 0), std::nullopt}, {3, 1, at(0, 10, 0), 0}};
	assets::Piece thing = asset.pieces.front();
	thing.skeleton.reset();
	thing.mesh.lists.front().bones.clear();
	thing.mesh.lists.front().format.weights = 0;
	for (const bool held : {false, true}) {
		thing.carried = assets::Carried{2, at(1, 0, 0), held};
		asset.pieces.push_back(thing);
	}
	convert::LocalPose pose;
	pose.weapon = {true, {0, 0, 0.70710678f, 0.70710678f}, {0, 0, 4}};
	const auto places = assets::carriedPlaces(asset, pose);
	check(places.size() == 3 && places[0] == formats::node::kIdentity, "only what is carried has a place");
	check(close(places[1][12], 1) && close(places[1][13], 11) && close(places[1][14], 0), "worn: on the bone");
	// Its own place, then the weapon's, then the bone's.
	check(close(places[2][12], 0) && close(places[2][13], 12) && close(places[2][14], 4) && close(places[2][1], 1), "held: where the animation has it");
	const std::vector<std::vector<convert::Matrix>> bones{{formats::node::kIdentity, formats::node::kIdentity}, {}, {}};
	sim::Player player;
	player.position = {100, 0, 50};
	testPalette(asset, bones, places);
	const auto model = placed(asset, Character::standing(asset, bones, player, places));
	// The first vertex of the worn one is at 0 10 0 in itself. A player who looks along +z is turned about.
	check(model.size() == 9 && close(model[3][0], 99) && close(model[3][1], 21) && close(model[3][2], 50), "drawn there");
	check(close(model[6][0], 110) && close(model[6][1], 12) && close(model[6][2], 46), "and the held one");
	assets::Asset lost = asset;
	lost.pieces[1].carried->node = 1u << 28;
	check(assets::carriedPlaces(lost, pose)[1] == formats::node::kIdentity, "a node that is not there");
	assets::Asset plain;
	plain.pieces.push_back(thing);
	check(assets::carriedPlaces(plain, pose) == std::vector{formats::node::kIdentity}, "nobody to carry it");
}

void testPoses() {
	using apps::Pose;
	apps::PoseChange change;
	check(change.share() == 1, "nothing changes");
	change.step(Pose::Crouching, 0.1f);
	check(change.share() == 0, "a change begins from what was");
	change.step(Pose::Crouching, 0.325f);
	check(std::abs(change.share() - 0.5f) < 0.01f, "a stance takes 0.65 s");
	change.step(Pose::Crouching, 0.4f);
	check(change.share() == 1, "and is there");
	change.step(Pose::Running, 0.1f);
	change.step(Pose::Running, convert::kFade / 2);
	check(std::abs(change.share() - 0.5f) < 0.01f && change.from == Pose::Crouching, "others are as fast as clips are");
	change.step(Pose::Dying, 0.1f);
	check(change.share() == 1, "what has a clip of its own fades by itself");
	change.step(Pose::Dying, 1e9f);
	check(change.since <= apps::PoseChange::kDone, "for ever");

	// docs/re/animsets.md: the kind's clip of getting down, forwards going down and backwards getting up.
	constexpr float kTakes = 0.6f;
	apps::PoseChange down{Pose::Standing, Pose::Crouching, 0.2f};
	check(down.stance() && down.intoStance(kTakes) == 0.2f, "going down: from its start");
	apps::PoseChange up{Pose::Crouching, Pose::Standing, 0.2f};
	check(up.intoStance(kTakes) == kTakes - 0.2f, "getting up: from its end");
	up.since = kTakes;
	check(!up.intoStance(kTakes), "then they stand");
	apps::PoseChange other{Pose::Crouching, Pose::Running, 0};
	check(!other.stance() && !other.intoStance(kTakes), "other changes go over as before");
}

void testGoing() {
	using apps::Pose;
	sim::Person one;
	one.yaw = 0;
	one.mind.going = one.mind.alarmed = one.mind.placed = true;
	const auto to = [&](float x, float z) {
		one.mind.goal = {x, z};
		return apps::poseOfGoing(one);
	};
	check(to(0, 50) == Pose::FightAhead && to(0, -50) == Pose::FightBack, "who fights goes ahead and back");
	check(to(50, 0) == Pose::FightLeft && to(-50, 0) == Pose::FightRight, "and to both sides, the right being at lower x");
	one.mind.placed = false;
	one.mind.speed = 69;
	check(to(0, -50) == Pose::Running, "others run as they face");
	one.mind.speed = 9;
	check(to(0, -50) == Pose::Walking, "or walk");
}

void testClipsInTurn() {
	check(apps::clipBefore(sim::kBlownDown[0]) == sim::kBlown[0] && apps::clipBefore(sim::kBlownDown[1]) == sim::kBlown[1] && apps::clipBefore(sim::kGetsUp[0]) == sim::kBlownDown[0] && apps::clipBefore(sim::kGetsUp[1]) == sim::kBlownDown[1], "one after the other");
	check(apps::clipBefore(sim::kBlown[0]) == sim::Clip::None && apps::clipBefore(sim::Clip::Fall1) == sim::Clip::None, "or from how they stand");
}

void testCrowd() {
	sim::Person person;
	person.position = {100, 0, 0};
	const auto seen = [&](float yaw, float range) { return apps::Crowd::inSight(person, {}, yaw, range); };
	check(seen(1.5707963f, 101) && seen(1.5707963f, 100) && !seen(1.5707963f, 99), "no farther than that");
	check(!seen(-1.5707963f, 200) && seen(0, 200) && seen(3.14159f, 200) && seen(-0.1f, 200) && !seen(-0.5f, 200), "nobody behind");
	person.position = {0, 300, 10};
	check(!seen(0, 200), "nor far above");
	// Where the rules say so, everyone asleep at a mission's start crouches; awake they stand, and keep standing asleep again.
	sim::Person still;
	using apps::Pose;
	check(apps::poseShown(still, true, true) == Pose::Crouching, "not yet awake: crouching");
	check(apps::poseShown(still, true, false) == Pose::Standing, "not yet awake, where the asleep stand: standing");
	still.asleep = false;
	check(apps::poseShown(still, true, true) == Pose::Standing, "awake: standing");
	still.asleep = true;
	still.woke = true;
	check(apps::poseShown(still, true, true) == Pose::Standing, "asleep again: standing");
	still.woke = false;
	still.stance = sim::Stance::Prone;
	check(apps::poseShown(still, true, true) == Pose::Lying, "lying stays lying");
	still.stance = sim::Stance::Standing;
	still.restrained = true;
	check(apps::poseShown(still, true, true) == Pose::Restrained, "the restrained as they are");
	still.restrained = false;
	still.health = 0;
	check(apps::poseShown(still, false, true) == Pose::Lying, "the dead as they are");
}

formats::CollisionPolygon across(float z) { return {{{-500, -500, z}, {500, -500, z}, {500, 500, z}, {-500, 500, z}}, 12}; }

void testChase() {
	const sim::Ground open(std::vector<formats::CollisionPolygon>{});
	sim::Player player;
	player.position = {100, 10, 200};
	player.pitch = sim::rules::kPitchRest;
	{
		// As the game's, from 19.66 to 19.06 with the hips from 11.3 to 10.7 as the weapon is raised.
		sim::Player still;
		check(close(apps::withHips(19.66f, still, 10.7f), 19.06f) && close(apps::withHips(19.66f, still, 11.3f), 19.66f) && close(apps::withHips(19.66f, still, std::nullopt), 19.66f), "the eye goes down with the hips");
		still.velocity = {30, 0};
		check(close(apps::withHips(19.66f, still, 10.7f), 19.66f), "standing still only");
		still.velocity = {};
		still.stance = sim::Stance::Crouching;
		check(close(apps::withHips(13.25f, still, 5), 13.25f), "and standing");
	}
	// Looking along +z, right is -x.
	const Chase behind = Chase::behind(open, kPlayRules, player, sim::eyeHeight(player.stance));
	{
		// Crouched and looking up as far as it goes the wanted eye is 0.35 over the feet; the drawn one stays 4.4 over the ground.
		const sim::Ground floor(std::vector<formats::CollisionPolygon>{{{{-500, 10, -500}, {500, 10, -500}, {500, 10, 500}, {-500, 10, 500}}, 12}});
		sim::Player low = player;
		low.stance = low.next = sim::Stance::Crouching;
		low.pitch = sim::rules::kPitchHigh;
		const sim::Vector want = sim::eyeOf(low, sim::eyeHeight(low.stance));
		const Chase up = Chase::behind(floor, kPlayRules, low, sim::eyeHeight(low.stance));
		check(want[1] < 11 && std::abs(up.eye[1] - 14.4f) < 1e-3f && up.eye[2] > want[2] && up.eye[2] < 200, "looking up crouched, held over the ground and drawn in toward the head");
		low.pitch = sim::rules::kPitchRest;
		const Chase level = Chase::behind(floor, kPlayRules, low, sim::eyeHeight(low.stance));
		check(level.eye == sim::eyeOf(low, sim::eyeHeight(low.stance)), "level, where it wants to be");
	}
	check(close(behind.eye[0], 100 - 3.99f) && close(behind.eye[1], 29.7f) && close(behind.eye[2], 200 - 17.75f), "behind");
	player.yaw = 1.5707963f;
	sim::Player dead = player;
	dead.health = 0;
	sim::Player looking = player;
	looking.binoculars = true;
	looking.zoom = 3;
	const Chase through = Chase::behind(open, kPlayRules, looking, 19.7f);
	check(through.eye[0] == looking.position[0] && through.eye[2] == looking.position[2] && through.eye[1] > looking.position[1] && through.scale[0] > 13 && behind.scale[0] < 1.6f, "through binoculars, from the head");
	sim::Player scoped = player;
	scoped.scope = 2;
	scoped.nearer = 3;
	scoped.climb = 0.1f;
	const Chase near = Chase::behind(open, kPlayRules, scoped, 19.7f);
	check(near.eye[0] == scoped.position[0] && close(near.eye[1], scoped.position[1] + 15.4f) && close(near.pitch, scoped.pitch + 0.1f) && std::abs(near.scale[1] - 8.6274f) < 0.01f && std::abs(near.scale[0] - 4.8889f) < 0.01f, "through a scope, and turned up by shots");
	scoped.scope = 1;
	scoped.nearer = sim::rules::kFirstStep;
	check(std::abs(Chase::behind(open, kPlayRules, scoped, 19.7f).scale[1] - 2.8025f) < 0.01f, "by its first step");
	scoped.health = 0;
	check(Chase::behind(open, kPlayRules, scoped, 19.7f).eye[1] > player.position[1] + 40, "not the dead");
	const Chase over = Chase::behind(open, kPlayRules, dead, 13.25f);
	check(over.pitch < -1.4f && over.eye[1] > player.position[1] + 40 && std::abs(over.eye[0] - player.position[0]) < 0.1f && std::abs(over.eye[2] - player.position[2]) < 0.1f, "over the dead");
	constexpr std::array<float, 2> kWider{1.4281f, 2.5202f};
	check(Chase::behind(open, kPlayRules, player, 13.25f, kWider).scale == kWider && Chase::behind(open, kPlayRules, dead, 13.25f, kWider).scale == kWider &&
			  Chase::behind(open, kPlayRules, player, 13.25f).scale == Chase{}.scale,
		  "the game's projection, the second's when none is given");
	scoped.health = 1;
	check(Chase::behind(open, kPlayRules, scoped, 19.7f, kWider).scale != kWider, "but a scope's its own");
	const Chase turned = Chase::behind(open, kPlayRules, player, 13.25f);
	check(close(turned.eye[0], 100 - 17.75f) && close(turned.eye[1], 23.25f) && close(turned.eye[2], 200 + 3.99f), "turned, and crouching");
	player.yaw = 0;
	player.pitch = sim::rules::kPitchHigh;
	const Chase up = Chase::behind(open, kPlayRules, player, 19.7f);
	check(close(up.eye[1], 16.9f) && close(up.eye[2], 200 - 9.8f), "looking up");
	player.pitch = 2;
	check(close(Chase::behind(open, kPlayRules, player, 19.7f).eye[1], 16.9f), "no farther than that");
	player.pitch = -2;
	check(close(Chase::behind(open, kPlayRules, player, 19.7f).eye[1], 42.7f), "nor down");

	player.pitch = sim::rules::kPitchRest;
	const sim::Ground wall(std::vector{across(190)});
	const Chase pulled = Chase::behind(wall, kPlayRules, player, 19.7f);
	check(pulled.eye[2] > 190.5f && pulled.eye[2] < 195, "in front of a wall behind");
	const sim::Ground against(std::vector{across(199.9f)});
	check(Chase::behind(against, kPlayRules, player, 19.7f).eye[2] < 200, "right at a wall it is no farther ahead than the head");

	// What is straight ahead is in the middle of the picture, what is to the right is right of it, and what is above, above.
	const render::Matrix m = behind.matrix();
	const auto seen = [&](float right, float above) {
		const float s = std::sin(behind.pitch), c = std::cos(behind.pitch);
		const std::array<float, 3> at{behind.eye[0] - right, behind.eye[1] + 100 * s + above, behind.eye[2] + 100 * c};
		std::array<float, 4> out{};
		for (std::size_t i = 0; i < 4; ++i) {
			out[i] = m[i] * at[0] + m[4 + i] * at[1] + m[8 + i] * at[2] + m[12 + i];
		}
		return std::array{out[0] / out[3], out[1] / out[3], out[2] / out[3], out[3]};
	};
	check(close(seen(0, 0)[0], 0) && close(seen(0, 0)[1], 0) && close(seen(0, 0)[3], 100, 0.1f) && seen(0, 0)[2] > 0 && seen(0, 0)[2] < 1, "straight ahead");
	check(close(seen(20, 0)[0], 1.571f * 0.2f) && seen(0, 20)[1] < -0.4f, "to the right, and up");
}

bool tells(const std::vector<std::string> &lines, const std::string &what) {
	return std::ranges::any_of(lines, [&](const std::string &line) { return line.contains(what); });
}

void testOverlay() {
	apps::Facts facts;
	facts.level = "DISC LEVEL";
	facts.device = "driver";
	facts.tick = 90;
	facts.player.position = {-279.2f, -0.001f, 0.5f};
	facts.player.yaw = -1.5707963f;
	facts.player.velocity = {3, -4};
	facts.eye = {1, 2, 3};
	facts.settings = render::Settings::enhanced();
	facts.extent = {1440, 816};
	facts.samples = 4;
	const auto lines = apps::describe(facts);
	check(tells(lines, "DISC LEVEL") && tells(lines, "driver") && tells(lines, "at -279.20 0.00 0.50  facing 270.0"), "where");
	check(tells(lines, "camera 1.00 2.00 3.00") && tells(lines, "speed 5.0  ahead 4.0  right 3.0"), "how fast");
	check(tells(lines, "standing, in the air") && tells(lines, "step aside off  target lock off  look around off") && tells(lines, "stick 0.00 0.00"), "nothing done");
	check(tells(lines, "look enhanced  1440x816  antialiasing 4x  smooth on  depth fine") && tells(lines, "fog off"), "enhanced");
	check(tells(lines, "game speed 1x  tick 90  time 1.5 s") && !tells(lines, "pictures/s"), "clock");
	check(!tells(lines, "objectives"), "no mission");
	facts.objectives = {sim::Standing::Done, sim::Standing::Waiting, sim::Standing::Active, sim::Standing::Failed};
	check(tells(apps::describe(facts), "objectives  active 3  done 1  failed 4") && !tells(apps::describe(facts), "over"), "objectives");
	facts.over = true;
	check(tells(apps::describe(facts), "mission over, objectives  active 3"), "over");
	facts.player.stance = sim::Stance::Crouching;
	facts.player.next = sim::Stance::Prone;
	facts.player.change = 0.1f;
	facts.player.grounded = facts.player.freeLook = true;
	facts.input = {255, 0, true, true, false, false};
	facts.settings = render::Settings::accurate();
	facts.extent = {480, 272};
	facts.samples = 1;
	facts.fog = render::Fog{{}, 100, 900};
	facts.speed = 0.5f;
	facts.framesPerSecond = 59.6f;
	const auto other = apps::describe(facts);
	check(tells(other, "crouching to prone, on the ground") && tells(other, "step aside on  target lock on  look around on") && tells(other, "stick 0.99 0.99"), "all done");
	check(tells(other, "look accurate  480x272  antialiasing off  smooth off  depth 16 bit") && tells(other, "fog 100 to 900") && tells(other, "game speed 0.5x") &&
			  tells(other, "60 pictures/s"), "accurate");

	// Every sign that is used has a picture of its own.
	for (const auto &all : {lines, other}) {
		for (const std::string &line : all) {
			check(std::ranges::none_of(line, [](char c) { return apps::signOf(c) == apps::signOf('~'); }), "signs for: " + line);
		}
	}
	const std::string signs = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.,:-+/()_%";
	for (std::size_t i = 0; i < signs.size(); ++i) {
		check(apps::signOf(signs[i]) != apps::signOf('~') && apps::signOf(signs[i]) != apps::signOf(' '), "a sign");
		for (std::size_t k = 0; k < i; ++k) {
			check(apps::signOf(signs[i]) != apps::signOf(signs[k]), std::string("not the same: ") + signs[i] + signs[k]);
		}
	}
	check(apps::signOf('q') == apps::signOf('Q'), "small letters");

	check(apps::darken(0).indices.empty() && apps::darken(2.5f).indices.empty(), "not dark at first");
	const auto tinted = apps::tint(0x80112233, 0.5f);
	check(tinted.indices.size() == 6 && tinted.vertices[0].color == std::array<std::uint8_t, 4>{0x11, 0x22, 0x33, 0x40} && apps::tint(0x80112233, 0).indices.empty() && apps::tint(0, 1).indices.empty(), "a colour");
	check(apps::darken(4).indices.size() == 6 && apps::darken(4).vertices[0].color[3] == 128 && apps::darken(7).vertices[2].color[3] == 255, "then all of it");
	check(apps::layOut({}).indices.empty(), "no lines");
	const apps::Flat flat = apps::layOut({"-"});
	// The panel and the one bar of the sign: 5 pixels wide from 8, in the fourth row of a line that starts at 9.
	check(flat.vertices.size() == 8 && flat.indices.size() == 12, "a panel and a bar");
	if (flat.vertices.size() == 8) {
		const auto &a = flat.vertices[4].position, &b = flat.vertices[6].position;
		check(close(a[0], 8.0f / 240 - 1, 1e-4f) && close(b[0], 13.0f / 240 - 1, 1e-4f) && close(a[1], 12.0f / 136 - 1, 1e-4f) && close(b[1], 13.0f / 136 - 1, 1e-4f), "where the bar is");
	}
	for (const std::vector<std::string> &text : {other, std::vector<std::string>{std::string(500, 'x')}}) {
		const apps::Flat whole = apps::layOut(text);
		check(std::ranges::all_of(whole.vertices, [](const render::Vertex &v) { return std::abs(v.position[0]) <= 1 && std::abs(v.position[1]) <= 1 && v.position[2] == 0; }) &&
				  std::ranges::all_of(whole.indices, [&](std::uint32_t i) { return i < whole.vertices.size(); }), "fits on the screen");
	}
}

}  // namespace

void testScenes() {
	constexpr std::uint32_t kCamera = 0x3B1CEE05, kHips = 5;
	const auto motion = [](const formats::Motion::Vector &from, const formats::Motion::Vector &speed, const formats::Motion::Quaternion &turn) {
		formats::Motion out;
		formats::Motion::Place place{0, 10, {}};
		for (std::size_t i = 0; i < 3; ++i) {
			place.curve[i] = {from[i], speed[i], 0, 0};
		}
		out.places = {place};
		out.turns = {{0, 10, turn, {}}};
		return out;
	};
	sim::Story story;
	const float s = std::sqrt(0.5f);
	// Half a turn about y, a quarter, and a quarter about x.
	story.program.motions = {motion({1, 2, 3}, {60, 0, 0}, {0, 1, 0, 0}), motion({10, 0, 20}, {0, 0, 60}, {0, s, 0, s}), motion({0, 9, 0}, {}, {s, 0, 0, s})};
	sim::State state;
	state.moving = {{1, 7, kCamera, 0, 30}, {1, apps::kScenePlayer, apps::kScenePlayer, 1, 60}, {1, apps::kScenePlayer, kHips, 2, 60}};
	check(!apps::sceneCamera(story, state) && !apps::scenePose({}, story, state, apps::kScenePlayer), "no scene");
	state.scene.script = 9;
	const auto camera = apps::sceneCamera(story, state);
	check(camera && std::abs(camera->eye[0] - 31) < 1e-3f && camera->eye[1] == 2 && std::abs(camera->yaw) < 1e-3f && std::abs(camera->pitch) < 1e-3f, "where it is now, and what it looks along");
	assets::Asset asset;
	asset.pieces.resize(1);
	formats::Skeleton skeleton;
	skeleton.nodes = {{1, 0, formats::node::kIdentity, std::nullopt}, {2, 0, formats::node::kIdentity, std::nullopt}, {kHips, 1, formats::node::kIdentity, 0}};
	asset.pieces[0].skeleton = skeleton;
	const auto posed = apps::scenePose(asset, story, state, apps::kScenePlayer);
	check(posed && std::abs(posed->at[0] - 10) < 1e-3f && std::abs(posed->at[2] - 80) < 1e-3f, "who acts is where they are in it");
	check(!apps::scenePose(asset, story, state, 12345), "and nobody else");
	// What it brings along, whose second part hangs from the first; the first turns by a quarter about y, and the second about x.
	assets::Library::Prop prop;
	prop.asset.pieces.resize(2);
	convert::Matrix hangs = formats::node::kIdentity;
	hangs[12] = 5;
	prop.thing.nodes = {{70, std::nullopt, formats::node::kIdentity, true, {1}}, {kHips, 0, hangs, true, {2}}};
	prop.nodes = {1, 0};
	check(!apps::scenePose(prop, story, state), "not there");
	state.moving.push_back({2, 8, 70, 1, 60});
	const auto still = apps::scenePose(prop, story, state);
	check(still && std::abs(still->at[0] - 10) < 1e-3f && std::abs(still->at[2] - 80) < 1e-3f && still->palette.size() == 3, "where it is");
	check(still && std::abs(still->palette[1][12]) < 1e-3f && std::abs(still->palette[1][14] + 5) < 1e-3f && std::abs(still->palette[2][14]) < 1e-3f, "its parts, of which piece each is");
	state.moving.push_back({2, 8, kHips, 2, 60});
	const auto turns = apps::scenePose(prop, story, state);
	check(turns && std::abs(turns->palette[1][13] - 9) < 1e-3f && std::abs(turns->palette[1][14]) < 1e-3f && std::abs(turns->palette[1][6] - 1) > 0.5f, "a part by its own track");
	state.moving.resize(3);
	state.moving[0].motion = state.moving[1].motion = 99;
	check(!apps::sceneCamera(story, state) && !apps::scenePose(asset, story, state, apps::kScenePlayer), "no such track");
}

void testPeople() {
	// A helmet, then two people moved by bones, then one with a skeleton whose lists have no bones.
	assets::Asset asset;
	asset.pieces.resize(4);
	formats::DrawList weighted;
	weighted.bones = {0, 1};
	for (const std::size_t i : {1u, 2u, 3u}) {
		asset.pieces[i].skeleton = formats::Skeleton{};
		asset.pieces[i].mesh.lists = {formats::DrawList{}};
	}
	asset.pieces[1].mesh.lists.push_back(weighted);
	asset.pieces[2].mesh.lists = {weighted};
	check(apps::firstOfPeople(asset) == 1, "people: the first of them");
	asset.pieces[2].mesh.lists = {formats::DrawList{}};
	check(!apps::firstOfPeople(asset), "people: one is not a library of them");
	asset.pieces[0].mesh.lists = {weighted};
	check(!apps::firstOfPeople(asset), "people: bones without a skeleton");
	check(!apps::firstOfPeople(assets::Asset{}), "people: none");
}

int main() {
	testScenes();
	testPeople();
	testWorn();
	testClipNumbers();
	testOfKind();
	testOver();
	testOffer();
	testSidekick();
	testObjectivePlace();
	testTumbling();
	testChoose();
	testStanding();
	testCarried();
	testCrowd();
	testPoses();
	testGoing();
	testClipsInTurn();
	testChase();
	testOverlay();
	return failures == 0 ? 0 : 1;
}
