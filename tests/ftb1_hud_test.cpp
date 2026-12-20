// Fireteam Bravo 1's playing HUD: which nodes of HUD.mb are drawn and what is written, from plain facts.
#include <algorithm>
#include <cmath>
#include <numbers>
#include <cstdio>
#include <string>

#include "formats/names.h"
#include "hud/ftb1_hud.h"

using namespace socom;
using formats::nameHash;

namespace {

int failures = 0;

void check(bool ok, const std::string &what) {
	if (!ok) {
		std::fprintf(stderr, "FAILED: %s\n", what.c_str());
		++failures;
	}
}

std::vector<std::uint32_t> path(std::initializer_list<const char *> names) {
	std::vector<std::uint32_t> out;
	for (const char *name : names) {
		out.push_back(nameHash(name));
	}
	return out;
}

const hud::Ftb1Piece *find(const hud::Ftb1Shown &shown, const std::vector<std::uint32_t> &at) {
	const auto found = std::ranges::find(shown.pieces, at, &hud::Ftb1Piece::path);
	return found == shown.pieces.end() ? nullptr : &*found;
}

const hud::Ftb1Line *line(const hud::Ftb1Shown &shown, const std::vector<std::uint32_t> &at) {
	const auto found = std::ranges::find(shown.lines, at, &hud::Ftb1Line::path);
	return found == shown.lines.end() ? nullptr : &*found;
}

hud::Ftb1Facts playing() {
	hud::Ftb1Facts facts;
	facts.player = {0.5f, 1, false};
	facts.mate = hud::Ftb1Facts::Who{1, 0, true};
	facts.ammo = hud::Ftb1Facts::Ammo{28, 30, 10};
	return facts;
}

void testCounts() {
	const hud::Ftb1Shown shown = hud::ftb1Playing(playing());
	const auto *bullets = line(shown, path({"weaponInfoBox", "bullets", "text_bullet_count"}));
	const auto *magazines = line(shown, path({"weaponInfoBox", "magazine", "text_mag_count"}));
	check(bullets != nullptr && bullets->text == "28/30", "the rounds in the magazine, of what it takes");
	check(magazines != nullptr && magazines->text == "10", "the magazines besides");
	check(bullets != nullptr && bullets->color == std::array<std::uint8_t, 4>{255, 255, 255, 255}, "white");
	hud::Ftb1Facts unarmed = playing();
	unarmed.ammo.reset();
	const hud::Ftb1Shown none = hud::ftb1Playing(unarmed);
	check(none.lines.empty(), "no counts without a gun");
	check(find(none, path({"reticule", "XM8_auto_burst", "ray_north"})) == nullptr, "nor a reticle");
	check(find(none, path({"weaponInfoBox"})) != nullptr, "but the box");
}

void testBoxes() {
	const hud::Ftb1Shown shown = hud::ftb1Playing(playing());
	const auto *meter = find(shown, path({"teammateInfoBox", "teammate1", "healthmeter"}));
	check(meter != nullptr && meter->across == 0.5f, "the player's meter as wide as their health");
	check(meter != nullptr && meter->color == std::array<std::uint8_t, 4>{0, 255, 0, 255}, "and green");
	const auto *ray = find(shown, path({"reticule", "XM8_auto_burst", "ray_north"}));
	check(ray != nullptr && ray->color == std::array<std::uint8_t, 4>{224, 224, 224, 255}, "the reticle's rays light grey");
	check(find(shown, path({"teammateInfoBox", "teammate1", "stance", "crouch"})) != nullptr, "their stance");
	check(find(shown, path({"teammateInfoBox", "teammate1", "stance", "stand"})) == nullptr, "only that one");
	check(find(shown, path({"teammateInfoBox", "teammate2", "AI_icons", "icon_moving"})) != nullptr, "the teammate on the way");
	hud::Ftb1Facts facts = playing();
	facts.mate->goes = false;
	facts.mate->health = 2;
	facts.player.stance = 2;
	const hud::Ftb1Shown other = hud::ftb1Playing(facts);
	check(find(other, path({"teammateInfoBox", "teammate2", "AI_icons", "icon_holding"})) != nullptr, "the teammate staying");
	check(find(other, path({"teammateInfoBox", "teammate1", "stance", "prone"})) != nullptr, "lying");
	const auto *full = find(other, path({"teammateInfoBox", "teammate2", "healthmeter"}));
	check(full != nullptr && full->across == 1, "a meter no wider than whole");
	facts.mate.reset();
	const hud::Ftb1Shown alone = hud::ftb1Playing(facts);
	check(find(alone, path({"teammateInfoBox", "teammate2"})) == nullptr, "no teammate's box without one");
}

void testOrder() {
	const hud::Ftb1Shown shown = hud::ftb1Playing(playing());
	check(!shown.pieces.empty() && shown.pieces.front().path == std::vector<std::uint32_t>{0x737F0D43}, "the piece of every state first");
	const auto at = [&](const std::vector<std::uint32_t> &p) { return std::ranges::find(shown.pieces, p, &hud::Ftb1Piece::path) - shown.pieces.begin(); };
	check(at(path({"teammateInfoBox", "teammate1"})) < at(path({"teammateInfoBox", "teammate1", "healthmeter"})), "a box before what is on it");
}

// The compass as FTB2's (docs/re/ui-hud-ftb1.md, Compass): the dial turned by pi less the yaw, the teammate's sign where FTB2's blip is.
void testCompass() {
	hud::Ftb1Facts facts = playing();
	facts.yaw = 0.5f;
	facts.toMate = std::array<float, 2>{0, 100};
	const hud::Ftb1Shown shown = hud::ftb1Playing(facts);
	const auto dial = 0xE521309Cu;
	const auto *plate = find(shown, {nameHash("compass"), dial, nameHash("plate")});
	check(plate != nullptr && std::abs(plate->turn - (std::numbers::pi_v<float> - 0.5f)) < 1e-6f, "the dial turned by pi less the yaw");
	const auto *mate = find(shown, {nameHash("compass"), dial, nameHash("objective_1")});
	check(mate != nullptr && mate->texture == nameHash("objective_bravo.tif"), "the teammate's sign in Bravo's picture");
	// 100 ahead is 100 * 23 / 300 from the middle, at the yaw less its bearing of 0.
	const float d = 100.0f * 23 / 300;
	check(mate != nullptr && std::abs(mate->shift[0] - d * std::sin(0.5f)) < 1e-4f && std::abs(mate->shift[1] - d * std::cos(0.5f)) < 1e-4f, "where FTB2's blip is");
	facts.toMate.reset();
	check(find(hud::ftb1Playing(facts), {nameHash("compass"), dial, nameHash("objective_1")}) == nullptr, "no sign without a teammate");
}

// A waypoint: the chevron at its point, the distance in metres above and the name below, centred.
void testMarks() {
	hud::Ftb1Facts facts = playing();
	facts.marks.push_back({"ALPHA", 1234, {200, 100}, 1});
	const hud::Ftb1Shown shown = hud::ftb1Playing(facts);
	const auto *chevron = find(shown, {0xD165391Cu});
	check(chevron != nullptr && chevron->at == std::array<float, 2>{200, 100}, "the chevron at the mark");
	const auto distance = std::ranges::find(shown.lines, std::string("123 m"), &hud::Ftb1Line::text);
	check(distance != shown.lines.end() && distance->centred && distance->at == std::array<float, 2>{200, 76}, "123 m, 24 above");
	const auto name = std::ranges::find(shown.lines, std::string("ALPHA"), &hud::Ftb1Line::text);
	check(name != shown.lines.end() && name->at == std::array<float, 2>{200, 111} && name->color[3] == 187, "the name 11 below, a little clear");
}

// The count is of all the magazines, the loaded one among them (O58): 10 at CHILE_VILLAGE's start, 28 in it and 9 full besides.
void testMagazines() {
	check(hud::ftb1Magazines(30, 9 * 30, 30) == 10, "the loaded one and nine besides: 10");
	check(hud::ftb1Magazines(28, 9 * 30, 30) == 10, "a part-used loaded one still counts");
	check(hud::ftb1Magazines(30, 8 * 30 + 22, 30) == 10, "a part-used spare counts whole");
	check(hud::ftb1Magazines(0, 2 * 30, 30) == 2, "an empty loaded one does not");
	check(hud::ftb1Magazines(5, 0, 0) == 0, "nothing without what a magazine takes");
}

// CHILE_VILLAGE's start, facing +x, as PPSSPP shows it (ui-hud-ftb1.md, "Which marks").
void testSlots() {
	const std::array<float, 3> from{1985, -70.5f, 2435};
	const float facing = std::numbers::pi_v<float> / 2;
	const std::vector<std::array<float, 3>> village{{2675, 40, 2545}, {3305, 40, 3015}, {3525, 40, 1345}, {3085, 40, 1995}};
	check(hud::ftb1Slots(village, from, facing) == std::vector<hud::Ftb1Slot>{{0, 1}, {3, 1}}, "CHARLIE and DELTA, the two nearest");
	const std::vector<std::array<float, 3>> without{village[1], village[2], village[3]};
	check(hud::ftb1Slots(without, from, facing) == std::vector<hud::Ftb1Slot>{{2, 1}, {0, 1}}, "DELTA and FOXTROT without CHARLIE");
	check(hud::ftb1Slots(village, from, -facing).empty(), "facing away, none");
	const auto near = hud::ftb1Slots({{from[0] + 175, from[1], from[2]}, {from[0] + 100, from[1], from[2]}}, from, facing);
	check(near.size() == 1 && near[0].mark == 0 && std::abs(near[0].shown - 0.5f) < 1e-5f, "half faded in at 17.5 m, none at 10 m");
	check(hud::ftb1Slots({{from[0] + 10001, from[1], from[2]}}, from, facing).empty(), "none beyond reach");
	hud::Ftb1Facts facts = playing();
	facts.marks.push_back({"ALPHA", 175, {200, 100}, 0.5f});
	const hud::Ftb1Shown shown = hud::ftb1Playing(facts);
	const auto *chevron = find(shown, {0xD165391Cu});
	check(chevron != nullptr && (*chevron->color)[3] == 128, "the chevron at half its alpha");
}

}  // namespace

// The map page: frame, then the player's sign and view where the player is, as at CHILE_VILLAGE's start, where the map opens on them.
void testMap() {
	hud::Ftb1Facts facts = playing();
	facts.at = {1985, 2435};
	facts.yaw = std::numbers::pi_v<float> / 2;
	facts.toMate = std::array<float, 2>{0, 20};
	const hud::Ftb1Shown shown = hud::ftb1Map(facts, {facts.at, 0.2f});
	const std::uint32_t tacmap = nameHash("tacmap");
	check(shown.underMap == 5 && shown.pieces.size() == 6 && shown.pieces[1].path == std::vector{tacmap} && shown.pieces[2].path == std::vector{tacmap, 0x2414ED60u}, "the frame, then the signs, under the lines");
	const auto *sign = find(shown, {tacmap, nameHash("SEAL_1")});
	check(sign != nullptr && sign->at == std::array<float, 2>{343.5f, 129.5f}, "the player at the middle");
	const auto *cone = find(shown, {tacmap, 0x7340144Eu});
	check(cone != nullptr && cone->at == sign->at && std::abs(std::cos(cone->turn)) < 1e-6f, "the view turned a quarter, to the right");
	// 100 units to the east is 20 pixels right.
	check(hud::onMap({facts.at, 0.2f}, {2085, 2435}, hud::kFtb1Map) == std::array<float, 2>{363.5f, 129.5f}, "0.2 pixels a unit");
	check(shown.lines.empty(), "no words: the page's own are the program's");
	const auto *mate = find(shown, {nameHash("compass"), 0xE521309Cu, nameHash("objective_1")});
	check(mate != nullptr && mate->at == std::array<float, 2>{343.5f, 129.5f + 4} && mate->texture == nameHash("objective_bravo.tif"), "the teammate 20 south, 4 pixels down, in Bravo's sign");
	facts.objectives = {{"First", false, true}, {"Under it", true, false}, {"Next", false, false}};
	const hud::Ftb1Shown listed = hud::ftb1Map(facts, {facts.at, 0.2f});
	check(listed.lines.size() == 3 && listed.lines[0].at == std::array{14.0f, 48.0f} && listed.lines[0].color == std::array<std::uint8_t, 4>{0x44, 0xBB, 0x44, 255}, "the current one first, green");
	check(listed.lines.size() == 3 && listed.lines[1].at == std::array{24.0f, 60.0f} && listed.lines[2].at == std::array{14.0f, 72.0f} && listed.lines[2].color[1] == 255, "a sub-objective further in, the next white");
}

// The map's buttons: 195 pixels a second at a full stick, 0.1 of scale a second between 0.15 and 0.4, and the two snaps.
void testMoveMap() {
	const hud::MapView start{{1000, 2000}, 0.2f};
	hud::Buttons buttons;
	buttons.right = 1;
	hud::MapView view = start;
	for (int i = 0; i < 60; ++i) {
		view = hud::ftb1MoveMap(view, buttons, {0, 0}, std::nullopt);
	}
	check(std::abs(view.centre[0] - (1000 + 195 / 0.2f)) < 0.1f && view.centre[1] == 2000, "a second right is 195 pixels");
	buttons = {};
	buttons.zoomIn = true;
	for (int i = 0; i < 600; ++i) {
		view = hud::ftb1MoveMap(view, buttons, {0, 0}, std::nullopt);
	}
	check(std::abs(view.scale - 0.4f) < 1e-6f, "no nearer than 0.4");
	buttons = {};
	buttons.zoomOut = true;
	for (int i = 0; i < 600; ++i) {
		view = hud::ftb1MoveMap(view, buttons, {0, 0}, std::nullopt);
	}
	check(std::abs(view.scale - 0.15f) < 1e-6f, "no farther than 0.15");
	buttons = {};
	buttons.pressed = ui::kSquare;
	check(hud::ftb1MoveMap(start, buttons, {5, 6}, std::nullopt).centre == std::array<float, 2>{5, 6}, "square: the player");
	buttons.pressed = ui::kCircle;
	check(hud::ftb1MoveMap(start, buttons, {5, 6}, std::array<float, 2>{7, 8}).centre == std::array<float, 2>{7, 8}, "circle: the objective");
	check(hud::ftb1MoveMap(start, buttons, {5, 6}, std::nullopt).centre == start.centre, "circle without a place does nothing");
}

int main() {
	testCounts();
	testBoxes();
	testOrder();
	testCompass();
	testMarks();
	testMagazines();
	testSlots();
	testMap();
	testMoveMap();
	return failures == 0 ? 0 : 1;
}
