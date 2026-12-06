// The HUD, with movies that are made here.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>
#include <string>

#include "formats/names.h"
#include "hud/hud.h"
#include "hud/messages.h"
#include "movie_builder.h"
#include "movie_code.h"

using namespace socom;
using namespace built;
using hud::Facts;
using hud::Hud;
using hud::State;
using ui::toText;
using Piece = Hud::Piece;

namespace {

int failures = 0;

void check(bool ok, const std::string &what) {
	if (!ok) {
		std::fprintf(stderr, "FAILED: %s\n", what.c_str());
		++failures;
	}
}

bool near(float a, float b, float by = 0.01f) { return std::abs(a - b) < by; }

// In its first frame, and whenever it is told something, it keeps what some variables are. It remembers what it heard of.
MovieDef film(const std::string &name, const std::vector<std::string> &variables) {
	MovieDef m;
	m.hash = formats::nameHash(name + ".swf");
	m.dictionary = {{0, 0}, {6, 0}};
	Code first(m.strings), heard(m.strings);
	for (Code *code : {&first, &heard}) {
		for (const std::string &one : variables) {
			code->push("kept_" + one).push(one).op(0x1C).op(0x1D);
		}
	}
	first.op(0x07).end();
	// Of two at once.
	heard.url("FSCommand:system_StartEvents", "");
	for (int i = 0; i < 2; ++i) {
		heard.push("heard").push("heard").op(0x1C).push(" ").op(0x21).push("system_CurrentEvent").op(0x1C).op(0x21).op(0x1D).url("FSCommand:system_NextEvent", "");
	}
	heard.push("valve_" + name).push(5).op(0x1D).end();
	Code pressed(m.strings);
	pressed.push("pressed").push(1).op(0x1D).end();
	m.buttons = {{{.frames = 4, .layers = {}, .box = {}, .code = {}}, {{0x1000, heard.bytes}, {0x20, pressed.bytes}}}};
	m.main = {.frames = 1, .layers = {{1, {{0, 1, 0, 0}}}}, .box = {}, .code = {{0, -1, first.bytes}}};
	return m;
}

const std::vector<std::string> kBox{"hudSpinfobox_name1", "hudSpinfobox_name2", "hudSpinfobox_health1", "hudSpinfobox_health2", "hudSpinfobox_stance1", "hudSpinfobox_aistate2",
									"hudSpinfobox_concealment1", "hudSpinfobox_state", "valve_opState"};

// Up and down and cross as the disc's has them.
MovieDef pause() {
	MovieDef m = film("pausemenu", {"PauseMenu_Count", "PauseMenu_Item_2", "PauseMenu_Item_9"});
	Code up(m.strings), down(m.strings), go(m.strings);
	up.push("hudPausemenu_move").push("PauseMenu_PreviousSelection").op(0x1C).op(0x1D).end();
	down.push("hudPausemenu_move").push("PauseMenu_NextSelection").op(0x1C).op(0x1D).push("now").push("PauseMenu_DisplayableSelection").op(0x1C).op(0x1D).end();
	go.url("FSCommand:PauseMenu_ExecuteSelection", "").end();
	m.buttons[0].second.push_back({0x100, up.bytes});
	m.buttons[0].second.push_back({0x400, down.bytes});
	m.buttons[0].second.push_back({0x10, go.bytes});
	return m;
}

// Cross chooses the third order, circle leaves.
MovieDef team() {
	MovieDef m = film("tcm", {"hudTcm_topString", "hudTcm_rightString", "hudTcm_leftSub1String", "hudTcm_leftSub3String", "hudTcm_leftSub4String", "hudTcm_LeftMenuCount", "hudTcm_RightMenuCount", "hudTcm_0Enabled", "hudTcm_1Enabled", "hudTcm_enableSubmenu", "hudTcm_3Enabled", "hudTcm_4Enabled", "hudTcm_rightSub1String", "hudTcm_rightSub2String"});
	Code go(m.strings), other(m.strings), unknown(m.strings), leave(m.strings), thrown(m.strings), beyond(m.strings);
	go.url("FSCommand:hudTcm_TcmCommandSelected", "7").end();
	other.url("FSCommand:hudTcm_TcmCommandSelected", "1").end();
	unknown.url("FSCommand:hudTcm_TcmCommandSelected", "4").end();
	leave.url("FSCommand:hudTcm_TcmClosed", "").end();
	thrown.url("FSCommand:hudTcm_TcmCommandSelected", "14").end();
	beyond.url("FSCommand:hudTcm_TcmCommandSelected", "15").end();
	m.buttons[0].second.push_back({0x10, go.bytes});
	m.buttons[0].second.push_back({0x100, other.bytes});
	m.buttons[0].second.push_back({0x400, unknown.bytes});
	m.buttons[0].second.push_back({0x8, leave.bytes});
	m.buttons[0].second.push_back({0x200, thrown.bytes});
	m.buttons[0].second.push_back({0x20, beyond.bytes});
	return m;
}

formats::MovieLibrary library() {
	auto parsed = formats::parseMovies(built::library({film("spinfobox", kBox), film("actions", {"hudAction_desc1", "hudAction_actionBack1", "hudAction_actionBack2"}),
													   film("weaponinfobox", {"hudWeaponInfobox_ammocount", "hudWeaponInfobox_firemode"}), film("weaponselection", {"hudWeaponSel_primaryWeaponName", "hudWeaponSel_secAmmoCount", "hudWeaponSel_equip1Name", "hudWeaponSel_e2AmmoCount", "hudWeaponSel_e3Enabled", "hudWeaponSel_current", "hudWeaponSel_primMode", "hudWeaponSel_mp"}),
													   film("scopes", {"hudScopes_zoomtext", "hudScopes_rangetext", "hudScopes_type", "hudScopes_digicam", "hudScopes_zoomtype", "hudScopes_asCurrentAmmo", "hudScopes_binocgauge", "armory_maTotal1", "valve_asCooldown"}), film("tacmap", {"hudTacmap_titleText", "hudTacmap_objDescription"}), pause(), team()}, {kFont}));
	check(parsed.has_value(), "movies");
	return parsed ? std::move(*parsed) : formats::MovieLibrary{};
}

Facts someFacts() {
	Facts f;
	f.player = {"ONE", 0.75f, 2, 0.5f};
	f.mate = {"TWO", 1.5f, 1, hud::kNotKnown};
	f.ammunition = "3/9";
	f.fireMode = 3;
	f.actions = {"OPEN", ""};
	return f;
}

void testMovies() {
	const auto movies = library();
	const auto made = Hud::make(movies, nullptr);
	check(made.has_value(), "made");
	if (!made) {
		return;
	}
	State state;
	Facts facts = someFacts();
	check(made->step(state, facts).has_value() && state.movies.size() == 3, "a step");
	const auto kept = [&](std::size_t movie, const std::string &name) {
		const auto &v = state.movies[movie].state.variables;
		const auto found = v.find("kept_" + name);
		return found == v.end() ? std::string("none") : toText(found->second);
	};
	const auto heard = [&](std::size_t movie) {
		const auto &v = state.movies[movie].state.variables;
		const auto found = v.find("heard");
		return found == v.end() ? std::string() : toText(found->second);
	};
	constexpr std::size_t kWeapon = 0, kActions = 1, kPeople = 2;  // as they are drawn
	check(kept(kPeople, "hudSpinfobox_name1") == "ONE" && kept(kPeople, "hudSpinfobox_name2") == "TWO", "names");
	check(kept(kPeople, "hudSpinfobox_health1") == "0.75" && kept(kPeople, "hudSpinfobox_health2") == "1", "health, at most full");
	check(kept(kPeople, "hudSpinfobox_stance1") == "2" && kept(kPeople, "hudSpinfobox_aistate2") == "1" && kept(kPeople, "hudSpinfobox_concealment1") == "0.5", "icons");
	check(kept(kPeople, "hudSpinfobox_state") == "0" && kept(kPeople, "valve_opState") == "0", "others are 0");
	check(kept(kWeapon, "hudWeaponInfobox_ammocount") == "3/9" && kept(kWeapon, "hudWeaponInfobox_firemode") == "3", "the weapon");
	check(kept(kActions, "hudAction_desc1") == "OPEN" && kept(kActions, "hudAction_actionBack1") == "1" && kept(kActions, "hudAction_actionBack2") == "0", "actions");
	(void)made->step(state, facts);
	check(heard(kPeople).empty(), "nothing is new");
	facts.player.health = 0.5f;
	facts.mate.posture = 4;
	(void)made->step(state, facts);
	check(heard(kPeople) == " 41 120" && heard(kWeapon) == " 41 120", "both, and all are told: " + heard(kPeople));
	check(kept(kPeople, "hudSpinfobox_health1") == "0.5", "and look again");
	check(toText(state.variables["valve_spinfobox"]) == "5", "a script's variable is the HUD's own here");
	(void)made->step(state, facts);
	check(heard(kPeople) == " 41 120", "once");
	const auto told = [&](const std::function<void(Facts &)> &change, const std::string &event) {
		const std::string before = heard(kPeople);
		change(facts);
		(void)made->step(state, facts);
		check(heard(kPeople) == before + " " + event + (event.contains(' ') ? "" : " 0"), "told of " + event + ": " + heard(kPeople).substr(before.size()));
	};
	told([](Facts &f) { f.ammunition = "2/9"; }, "43");
	told([](Facts &f) { f.fireMode = 1; }, "101");
	told([](Facts &f) { f.actions[1] = "X"; }, "39");
	told([](Facts &f) { f.mate.hidden = 0.25f; }, "100");
	told([](Facts &f) {
		f.ammunition = "1/9";
		f.fireMode = 2;
		f.player.posture = 0;
	}, "41 43");
	const std::string before = heard(kPeople);
	(void)made->step(state, facts);
	check(heard(kPeople) == before, "what it does not listen to is not kept");
	check(std::ranges::all_of(state.movies, [](const State::Movie &m) { return m.state.problems == 0; }), "no problems");

	const formats::MovieLibrary none;
	const auto missing = Hud::make(none, nullptr);
	check(!missing && missing.error().message.contains("weaponinfobox"), "a movie that is missing");
}

void testViews() {
	const auto movies = library();
	const auto made = Hud::make(movies, nullptr);
	if (!made) {
		check(false, "views");
		return;
	}
	State state;
	Facts facts = someFacts();
	facts.items = {hud::Item{"ONE", "1/2", 3, true}, {"TWO", "3/4", 1, true}, {"CROSS", "x5", 0, true}, {"CIRCLE", "x6", 0, false}, {"SQUARE", "x7", 0, true}, {"TRIANGLE", "", 0, true}};
	facts.inHands = 1;
	(void)made->step(state, facts);
	const auto variable = [&](const std::string &name) {
		const auto &v = state.movies.back().state.variables;
		const auto found = v.find("kept_" + name);
		return found == v.end() ? std::string("none") : toText(found->second);
	};
	check(state.movies.size() == 3 && variable("hudWeaponSel_current") == "none", "as usual");
	facts.view = hud::View::Wheel;
	(void)made->step(state, facts);
	check(state.movies.size() == 3 && variable("hudWeaponSel_primaryWeaponName") == "ONE" && variable("hudWeaponSel_secAmmoCount") == "3/4" && variable("hudWeaponSel_equip1Name") == "SQUARE" && variable("hudWeaponSel_e2AmmoCount") == "x5", "the wheel");
	check(variable("hudWeaponSel_e3Enabled") == "1" && variable("hudWeaponSel_current") == "1" && variable("hudWeaponSel_primMode") == "3" && variable("hudWeaponSel_mp") == "0", "and what is in the hands");
	// Pictures of the items, and of what is in the hands also for a while after.
	facts.items[3].there = false;
	(void)made->step(state, facts);
	const auto pictured = [&] {
		std::vector<std::size_t> out;
		for (const Hud::Picture &one : Hud::pictures(state)) {
			out.push_back(one.item);
			check(one.at[2] < -30 && one.scale > 0.5f, "before the eye");
		}
		return out;
	};
	check(pictured() == std::vector<std::size_t>{0, 1, 2, 4, 5, 1}, "what there is, and what is in the hands");
	facts.view = hud::View::Usual;
	(void)made->step(state, facts);
	check(pictured() == std::vector<std::size_t>{1}, "that stays");
	for (int i = 0; i < 360; ++i) {
		(void)made->step(state, facts);
	}
	check(pictured().size() == 1, "for some 6 s");
	for (int i = 0; i < 20; ++i) {
		(void)made->step(state, facts);
	}
	check(pictured().empty(), "and goes");
	facts.inHands = -1;
	facts.view = hud::View::Wheel;
	(void)made->step(state, facts);
	facts.inHands = 99;
	(void)made->step(state, facts);
	check(pictured().size() == 5, "nothing that is not there");
	facts.inHands = 1;
	facts.items[3].there = true;
	facts.view = hud::View::Scopes;
	facts.zoom = 6;
	facts.range = "12.5m";
	facts.photo = true;
	(void)made->step(state, facts);
	check(state.movies.size() == 1 && variable("hudScopes_zoomtext") == "x6.0" && variable("hudScopes_rangetext") == "12.5m" && variable("hudScopes_type") == "1" && variable("hudScopes_digicam") == "1", "through the binoculars");
	check(variable("hudScopes_asCurrentAmmo") == "0" && variable("armory_maTotal1") == "0", "nothing to call");
	for (const auto &[left, calling, gauge, cooling] : {std::tuple{3, 0.0f, "0", "0"}, {3, 0.5f, "0.5", "0"}, {2, -5.0f, "0", "1"}, {2, 7.0f, "1", "0"}}) {
		facts.strikes = left;
		facts.allStrikes = 3;
		facts.calling = calling;
		Hud::show(state, hud::Page::Playing, facts);
		(void)made->step(state, facts);
		check(variable("hudScopes_asCurrentAmmo") == std::to_string(left) && variable("armory_maTotal1") == "3" && variable("hudScopes_binocgauge") == gauge && variable("valve_asCooldown") == cooling, "what is called");
	}
	facts.view = hud::View::Usual;
	(void)made->step(state, facts);
	check(state.movies.size() == 3, "and back");
	Hud::show(state, hud::Page::Pause, facts);
	facts.view = hud::View::Wheel;
	(void)made->step(state, facts);
	check(state.movies.size() == 1, "not over other pages");
	Hud::show(state, hud::Page::Playing, facts);
	facts.view = hud::View::Sight;
	facts.photo = false;
	const auto seen = [&](const std::string &name) {
		const auto &v = state.movies.front().state.variables;
		const auto found = v.find("kept_" + name);
		return found == v.end() ? std::string("none") : toText(found->second);
	};
	for (const auto &[times, gauge, text] : {std::tuple{1.5f, "0", "x1.5"}, {3.f, "1", "x3.0"}, {4.f, "2", "x4.0"}, {6.f, "3", "x6.0"}, {8.f, "4", "x8.0"}, {2.f, "1", "x2.0"}, {16.f, "1", "x16.0"}}) {
		facts.zoom = times;
		Hud::show(state, hud::Page::Playing, facts);
		(void)made->step(state, facts);
		check(state.movies.size() == 2 && seen("hudScopes_zoomtext") == text && seen("hudScopes_type") == "0" && seen("hudScopes_zoomtype") == gauge && seen("hudScopes_digicam") == "0", std::string("through a scope, ") + text);
	}
	check(Hud::pieces(state).empty(), "with its own reticle");
	facts.view = hud::View::Scopes;
	(void)made->step(state, facts);
	check(seen("hudScopes_type") == "1" && seen("hudScopes_zoomtype") == "0" && !Hud::pieces(state).empty(), "the binoculars are another");
	{
		// A launcher in the hands, chosen by square: its bracket in place of the dot and ticks, five times as large.
		hud::State launching = state;
		launching.facts.view = hud::View::Usual;
		launching.facts.inHands = 4;
		launching.facts.launching = true;
		const auto shown = Hud::pieces(launching);
		const bool bracket = std::ranges::any_of(shown, [](const auto &one) { return one.what == hud::Hud::Piece::What::Launcher && one.scale == 5; });
		const bool dot = std::ranges::any_of(shown, [](const auto &one) { return one.what == hud::Hud::Piece::What::Dot || one.what == hud::Hud::Piece::What::Up; });
		check(bracket && !dot, "a launcher's reticle");
		// Claymores, also chosen by square, keep the usual one.
		launching.facts.launching = false;
		const auto usual = Hud::pieces(launching);
		check(std::ranges::none_of(usual, [](const auto &one) { return one.what == hud::Hud::Piece::What::Launcher; }) && std::ranges::any_of(usual, [](const auto &one) { return one.what == hud::Hud::Piece::What::Dot; }), "the square's slot alone gives no launcher's reticle");
		// Claymores have none.
		launching.facts.aimed = false;
		const auto none = Hud::pieces(launching);
		check(std::ranges::none_of(none, [](const auto &one) { return one.what == hud::Hud::Piece::What::Dot || one.what == hud::Hud::Piece::What::Up || one.what == hud::Hud::Piece::What::Launcher; }), "no reticle for what is not aimed");
	}
	facts.view = hud::View::Sight;
	facts.zoom = 1.5f;
	(void)made->step(state, facts);
	facts.zoom = 3;
	// Told of it, if it can hear.
	(void)made->step(state, facts);
	check(state.movies.size() == 2 && state.facts.zoom == 3, "another step");
	Hud::show(state, hud::Page::Pause, facts);
	check(hud::inMetres(0) == "0.0m", "metres");
	const auto white = hud::drawWhite(0.5f);
	check(white.vertices.size() == 6 && white.vertices[2].x == 9600 && white.vertices[2].y == 5440 && white.color[3] == 127 && hud::drawWhite(5).color[3] == 255, "white over the whole screen");
	const auto first = hud::drawStep(100, 50, 20, 0, false), last = hud::drawStep(100, 50, 20, 1, true), far = hud::drawStep(100, 50, 500, 0, false);
	check(first.vertices.size() == 24 && last.vertices.size() == 6 && last.color[0] == 255 && last.color[1] == 0 && first.color[1] > 100, "squares of a throw");
	check(far.vertices[0].x > first.vertices[0].x && std::isfinite(hud::drawStep(0, 0, 0, 0, false).vertices[0].x), "smaller when they are far");
}

void testPages() {
	const auto movies = library();
	const auto made = Hud::make(movies, nullptr);
	if (!made) {
		check(false, "pages");
		return;
	}
	State state;
	Facts facts = someFacts();
	facts.mission = "PLACE";
	facts.at = {100, 200};
	facts.objectives = {{"A", "DO A", false, false, {}}, {"B", "DO B", true, false, {}}};
	facts.choices = {"GO", "STAY", "LEAVE"};
	(void)made->step(state, facts);
	const auto variable = [&](const std::string &name) {
		const auto &v = state.movies[0].state.variables;
		const auto found = v.find(name);
		return found == v.end() ? std::string("none") : toText(found->second);
	};
	const auto go = [&](hud::Buttons buttons, int steps = 1) {
		for (int i = 0; i < steps; ++i) {
			(void)made->step(state, facts, buttons);
		}
	};
	Hud::show(state, hud::Page::Map, facts);
	go({});
	check(state.movies.size() == 1 && variable("kept_hudTacmap_titleText") == "PLACE" && variable("kept_hudTacmap_objDescription") == "DO A", "the map, with the first of the objectives");
	check(near(state.map.centre[0], 100) && near(state.map.scale, 0.2f) && state.selected == -1, "where the player is");
	go({.pressed = ui::kDown});
	go({.pressed = ui::kDown});
	go({});
	check(state.selected == 1 && variable("kept_hudTacmap_objDescription") == "DO B", "the next");
	go({.pressed = ui::kDown});
	check(state.selected == 0, "round to the first");
	go({.pressed = ui::kUp});
	check(state.selected == 1, "and back");
	go({.pressed = ui::kUp});
	check(state.selected == 0, "to the first");
	facts.objectives[1].at = {700, 800};
	go({.pressed = ui::kUp});
	check(state.selected == 1 && near(state.map.centre[0], 700) && near(state.map.centre[1], 800), "there");
	go({.right = 1}, 30);
	go({.pressed = ui::kCircle});
	check(near(state.map.centre[0], 700), "there again");
	go({.pressed = ui::kDown});
	check(state.selected == 0 && near(state.map.centre[0], 700), "nowhere that is known");
	go({.pressed = ui::kSquare});
	go({.zoomIn = true}, 60);
	check(near(state.map.scale, 0.3f), "nearer");
	go({.zoomIn = true}, 600);
	check(near(state.map.scale, hud::kLargest), "at most");
	go({.zoomOut = true}, 600);
	check(near(state.map.scale, hud::kSmallest), "farther");
	state.map.scale = 0.2f;
	go({.right = 1, .down = -0.5f}, 30);
	check(near(state.map.centre[0], 100 + 457.5f, 1) && near(state.map.centre[1], 200 - 228.8f, 1), "moved");
	go({.pressed = ui::kSquare});
	check(near(state.map.centre[0], 100) && near(state.map.centre[1], 200), "back to the player");
	go({.dragged = {20, -10}});
	check(near(state.map.centre[0], 0) && near(state.map.centre[1], 250), "dragged with the mouse, so far on the screen");
	go({.wheel = 2});
	check(near(state.map.scale, 0.25f), "nearer by the wheel");
	go({.wheel = -100});
	check(near(state.map.scale, hud::kSmallest), "farther, at most");
	state.map.scale = 0.2f;
	go({.pressed = ui::kSquare});
	check(variable("pressed") == "none", "the map's movie hears of no buttons");
	const auto there = Hud::pieces(state);
	check(there.size() == 2 && there[0].what == Piece::What::MapView && near((*there[1].at)[0], 350) && near((*there[1].at)[1], 152) && near(there[0].turn, 3.14159f + facts.yaw), "signs of the map");
	facts.toMate = {50, 100};
	go({});
	check(Hud::pieces(state).size() == 3 && near((*Hud::pieces(state)[1].at)[0], 360) && near((*Hud::pieces(state)[1].at)[1], 172), "with the teammate's");
	facts.toMate = {5000, 0};
	go({});
	check(Hud::pieces(state).size() == 2, "not outside the map");

	facts.sides = {"UP", "DOWN", "LEFT", "RIGHT"};
	facts.orders = {"A", "B", "C"};
	Hud::show(state, hud::Page::Team, facts);
	go({});
	const auto ofTeam = [&](const std::string &name) {
		const auto &v = state.movies.back().state.variables;
		const auto found = v.find("kept_hudTcm_" + name);
		return found == v.end() ? std::string("none") : toText(found->second);
	};
	check(state.movies.size() == 3 && ofTeam("topString") == "UP" && ofTeam("rightString") == "RIGHT" && ofTeam("leftSub3String") == "C" && ofTeam("leftSub4String").empty() && ofTeam("rightSub1String").empty(), "the team menu");
	check(ofTeam("LeftMenuCount") == "3" && ofTeam("RightMenuCount") == "0" && ofTeam("0Enabled") == "1" && ofTeam("3Enabled") == "1" && ofTeam("4Enabled") == "0", "what there is in it");
	check(!Hud::pieces(state).empty(), "over the picture");
	go({.pressed = ui::kCross});
	go({});
	check(state.ordered == 2 && !state.closed && state.closing > 0, "an order, and it closes");
	go({.pressed = ui::kUp});
	check(state.ordered == 2, "no other while it does");
	state.ordered.reset();
	state.closing = 0;
	go({.pressed = ui::kUp});
	check(state.ordered == 3, "the side that is up");
	state.ordered.reset();
	state.closing = 0;
	go({.pressed = ui::kDown});
	check(state.ordered == -1, "none that is known");
	state.closing = 0;
	go({.pressed = ui::kCircle});
	go({});
	check(state.closed, "left");
	facts.plants = true;
	Hud::show(state, hud::Page::Team, facts);
	go({});
	check(ofTeam("LeftMenuCount") == "0" && ofTeam("leftSub1String").empty() && ofTeam("0Enabled") == "1" && ofTeam("1Enabled") == "0" && ofTeam("3Enabled") == "0" && ofTeam("4Enabled") == "1" && ofTeam("enableSubmenu") == "0", "only the right, where a satchel can go");
	state.ordered.reset();
	go({.pressed = ui::kDown});
	check(state.ordered == 5, "which tells the teammate to plant it");
	state.ordered.reset();
	state.closing = 0;
	go({.pressed = ui::kRight});
	check(state.ordered == -1, "nothing to throw there");
	facts.plants = false;
	// The right list: what the teammate can throw, from 13 on.
	facts.carried = {"X", "Y"};
	Hud::show(state, hud::Page::Team, facts);
	go({});
	check(ofTeam("RightMenuCount") == "2" && ofTeam("rightSub2String") == "Y" && ofTeam("4Enabled") == "1", "what the teammate can throw");
	state.ordered.reset();
	state.closing = 0;
	go({.pressed = ui::kRight});
	check(state.ordered == 3 + 3 + 1, "the second of it");
	state.ordered.reset();
	state.closing = 0;
	go({.pressed = ui::kSquare});
	check(state.ordered == -1, "not one that is not there");
	facts.carried.clear();
	// Pages are told to close, and say when they have. One that says nothing is over after a while.
	for (const auto &[page, event] : {std::pair{hud::Page::Map, "300"}, {hud::Page::Team, "304"}}) {
		Hud::show(state, page, facts);
		go({});
		Hud::close(state);
		Hud::close(state);
		go({});
		check(variable("heard").ends_with(std::string(" ") + event + " 0") && !state.closed, std::string("told by ") + event + ": " + variable("heard"));
		go({.pressed = ui::kCross}, 70);
		check(state.closed && !state.chosen && !state.ordered, "over after a while, and not listening");
	}
	Hud::show(state, hud::Page::Pause, facts);
	go({});
	Hud::close(state);
	check(state.closed, "the pause menu is gone at once");
	Hud::show(state, hud::Page::Playing, facts);
	go({});
	Hud::close(state);
	check(state.closing == 0, "there is nothing to close");
	Hud::show(state, hud::Page::Pause, facts);
	go({});
	check(variable("kept_PauseMenu_Count") == "3" && variable("kept_PauseMenu_Item_2") == "STAY" && variable("kept_PauseMenu_Item_9").empty() && Hud::pieces(state).empty(), "the pause menu");
	go({.pressed = ui::kUp});
	check(state.choice == 0, "the first");
	go({.pressed = ui::kDown});
	check(state.choice == 1 && variable("now") == "2" && !state.chosen, "the next choice");
	go({.pressed = ui::kDown}, 5);
	check(state.choice == 2, "the last");
	go({.pressed = ui::kCross});
	check(state.chosen == 2, "chosen");
	facts.choices.clear();
	go({.pressed = ui::kDown});
	check(state.choice == 0, "none to choose from");
	Hud::show(state, hud::Page::Playing, facts);
	go({});
	check(state.movies.size() == 3 && !state.chosen, "and goes on");
	state.choice = 2;
	Hud::show(state, hud::Page::Pause, facts);
	check(state.choice == 0, "from the first again");
}

void testDrawing() {
	using hud::drawMap;
	using hud::MapView;
	const MapView view{{0, 0}, 1};
	const auto at = hud::onMap({{10, 20}, 0.5f}, {30, 60});
	check(near(at[0], 360) && near(at[1], 172), "on the map");
	const auto white = drawMap({{0, false, 0, {{0, 0}, {10, 0}}}}, view);
	check(drawMap({{0, false, 0, {{0, 0}, {10, 0}, {10, 10}}}}, view).size() == 1, "no area");
	const std::vector<formats::MapLine> places{{6, false, 4, {{0, 0}, {10, 0}, {10, 10}}}, {6, false, 5, {{0, 0}, {10, 0}, {10, 10}}}};
	const std::vector<std::uint32_t> four{4}, none{9};
	check(drawMap(places, view).empty() && drawMap(places, view, none).empty() && drawMap(places, view, four).size() == 2 && drawMap(places, view, four)[0].color[0] == 176, "the area of an objective");
	check(white.size() == 1 && white[0].color == formats::Color{255, 255, 255, 255} && white[0].vertices.size() == 6 && !white[0].texture, "a line");
	if (!white.empty()) {
		float top = 1e9f, bottom = 0, right = 0;
		for (const ui::Vertex &v : white[0].vertices) {
			top = std::min(top, v.y);
			bottom = std::max(bottom, v.y);
			right = std::max(right, v.x);
		}
		check(near(bottom - top, 20) && near(right, 360 * 20), "a pixel wide");
	}
	check(drawMap({{0, false, 0, {{-5000, 0}, {-400, 0}}}}, view).empty() && drawMap({{6, false, 0, {{0, 0}, {1, 1}}}}, view).empty() && drawMap({{99, false, 0, {{0, 0}, {1, 1}}}}, view).empty() &&
			  drawMap({{0, false, 0, {{0, 0}}}}, view).empty() && drawMap({{0, false, 0, {{0, 0}, {0, 0}}}}, view).empty(), "nothing to see");
	const auto area = drawMap({{4, true, 0, {{-1000, -1000}, {1000, -1000}, {1000, 1000}, {-1000, 1000}}}}, view);
	float most = 0, least = 1e9f;
	check(area.size() == 1 && area[0].color == formats::Color{87, 112, 176, 119}, "an area, whose border is not seen");
	float covered = 0;
	for (const ui::Draw &draw : area) {
		for (std::size_t i = 0; i + 2 < draw.vertices.size(); i += 3) {
			const ui::Vertex &a = draw.vertices[i], &b = draw.vertices[i + 1], &c = draw.vertices[i + 2];
			covered += std::abs((b.x - a.x) * (c.y - a.y) - (c.x - a.x) * (b.y - a.y)) / 2;
			for (const ui::Vertex &v : {a, b, c}) {
				most = std::max(most, v.x);
				least = std::min(least, v.x);
			}
		}
	}
	const auto &w = hud::kMapWindow;
	check(near(most, w[2] * 20) && near(least, w[0] * 20) && near(covered / ((w[2] - w[0]) * (w[3] - w[1]) * 400), 1, 0.001f), "cut at the window");
	const auto movies = library();
	const ui::Draw text = hud::drawText(movies, 0, 10, 20, "AB", {1, 2, 3, 4});
	check(text.texture.has_value() && text.vertices.size() == 12 && text.color == formats::Color{1, 2, 3, 4} && hud::drawText(movies, 9, 0, 0, "A", {}).vertices.empty(), "a text");
	const auto mark = hud::drawMark(movies, "AB", 483.7f, 100.2f, 60);
	check(!mark.empty() && mark[0].color == formats::Color{0xD8, 0xF0, 0xFF, 140}, "a mark");
	check(hud::drawMark(movies, "AB", 1, 700, 60).empty() && hud::drawMark(movies, "AB", 1, 100, -200).empty(), "not beside the screen");
	const std::array<std::uint32_t, 2> numbers{80, 180};
	check(hud::withNumbers("+$1v ($2v)", numbers) == "+80 (180)" && hud::withNumbers("$3v $0v $1 $", numbers) == "$3v $0v $1 $" && hud::withNumbers("$1v", {}) == "$1v", "numbers in texts");
	// Messages: a box and its texts, the last one lowest, in the middle, and gone after a while.
	using Message = hud::Message;
	std::vector<Message> said;
	hud::pass(said, 0.5f, std::vector<Message>{{"A"}, {"AB"}});
	check(said.size() == 2 && said[0].age == 0, "said");
	auto lines = hud::drawMessages(movies, said);
	const auto sides = [](const ui::Draw &draw) {
		const auto [left, right] = std::ranges::minmax(draw.vertices, {}, &ui::Vertex::x);
		const auto [high, low] = std::ranges::minmax(draw.vertices, {}, &ui::Vertex::y);
		return std::array{left.x / 20, high.y / 20, right.x / 20, low.y / 20};
	};
	using Sides = std::array<float, 4>;
	check(lines.size() == 3 && sides(lines[0]) == Sides{113, 223, 368, 273} && !lines[0].texture && lines[0].color[3] == 51, "a box");
	check(near(lines[2].vertices[0].y - lines[1].vertices[0].y, 240) && lines[2].color[3] == 249 && std::abs(sides(lines[1])[0] + sides(lines[1])[2] - 480) < 12, "lines");
	hud::pass(said, 5.5f, std::vector<Message>{{"B"}});
	lines = hud::drawMessages(movies, said);
	check(said.size() == 3 && lines.size() == 4 && lines[1].color[3] == 124 && lines[3].color[3] == 249, "fade");
	hud::pass(said, 0.5f, {});
	lines = hud::drawMessages(movies, said);
	check(lines.size() == 2 && lines[0].color[3] == 51, "are gone");
	hud::pass(said, 0.25f, {});
	check(said.size() == 1 && said[0].text == "B", "and their box");
	hud::pass(said, 0, std::vector<Message>(9, Message{"A#NA"}));
	lines = hud::drawMessages(movies, said);
	check(said.size() == 3 && said[0].text == "A#NA" && lines.size() == 4 && sides(lines[0]) == Sides{113, 187, 368, 273}, "no more than three, in a box that grows");
	// At the top there is another box, that does not.
	said = {{"A", 0, 2, true}, {"A#NA", 0, 1, true}, {"B"}};
	lines = hud::drawMessages(movies, said);
	check(lines.size() == 5 && sides(lines[0]) == Sides{80, 0, 390, 56} && sides(lines[3]) == Sides{113, 223, 368, 273} && sides(lines[1])[0] < 95, "two boxes");
	const float up = lines[1].vertices[0].y;
	hud::pass(said, 2.0f, {});
	lines = hud::drawMessages(movies, said);
	check(said.size() == 3 && lines.size() == 4 && near(lines[1].vertices[0].y - up, 480) && lines[1].color[3] == 249, "what is left goes down");
	hud::pass(said, 1.1f, {});
	lines = hud::drawMessages(movies, said);
	check(said.size() == 2 && lines.size() == 3 && lines[0].color[3] == 25 && lines[1].color[3] == 51, "the box goes last");
	hud::pass(said, 0, std::vector<Message>(40, Message{"A", 0, 1, true}));
	check(said.size() == 17, "no more than that there");
	check(hud::drawMessages({}, said).empty(), "without a font");
}

void testReticle() {
	const auto movies = library();
	const auto made = Hud::make(movies, nullptr);
	if (!made) {
		return;
	}
	State state;
	Facts facts;
	const auto go = [&](float opened) {
		facts.opened = opened;
		(void)made->step(state, facts);
		return state.spread;
	};
	check(near(go(0), hud::kRest) && near(go(1.5f), hud::kRest + 3) && near(go(-1), hud::kRest), "as far as shots scatter");
}

void testPieces() {
	State state;
	state.facts.yaw = 0.7854f;
	const auto find = [&](Piece::What what) {
		for (const Piece &piece : Hud::pieces(state)) {
			if (piece.what == what) {
				return std::optional(piece);
			}
		}
		return std::optional<Piece>();
	};
	check(Hud::pieces(state).size() == 8 && !find(Piece::What::Mate), "nobody else");
	using Tick = std::array<std::uint8_t, 3>;
	for (const auto &[over, color] : {std::pair{hud::Over::Nobody, Tick{0xE0, 0xE0, 0xE0}}, std::pair{hud::Over::Enemy, Tick{0xE0, 0x18, 0x18}}, std::pair{hud::Over::Other, Tick{0x18, 0xE0, 0x18}}}) {
		state.facts.over = over;
		const auto piece = find(Piece::What::Left);
		check(piece && piece->color && std::ranges::equal(std::span(*piece->color).first(3), color), "whom the reticle is on");
	}
	check(near(find(Piece::What::Dial)->turn, 3.14159f - 0.7854f) && !find(Piece::What::Dial)->color, "the dial");
	// Distances and places as they were seen in the game.
	const auto blip = [&](float x, float z) {
		state.facts.toMate = {x, z};
		return find(Piece::What::Mate)->shift;
	};
	const auto is = [](const std::array<float, 2> &a, float x, float y) { return near(a[0], x, 0.03f) && near(a[1], y, 0.03f); };
	check(is(blip(0.08f, 30.01f), 1.629f, 1.629f) && is(blip(40.08f, 0.01f), -2.164f, 2.178f) && is(blip(-59.92f, 20), 4.332f, -2.172f) && is(blip(150.12f, 0.05f), -8.117f, 8.156f) &&
			  is(blip(-29.92f, -29.99f), 0, -3.246f), "where the teammate is");
	const auto close = blip(0, 1), far = blip(0, 5000);
	check(near(std::hypot(close[0], close[1]), 2.3f) && near(std::hypot(far[0], far[1]), 23), "not too near, nor too far");
	state.spread = 5.48f;
	check(near(find(Piece::What::Up)->shift[1], 5.48f) && near(find(Piece::What::Left)->shift[0], -5.48f) && near(find(Piece::What::Down)->shift[1], -5.48f) &&
			  near(find(Piece::What::Right)->shift[0], 5.48f), "ticks");
	check(std::abs((*find(Piece::What::Up)->color)[3] - 138) <= 1, "and how clear they are");
	state.spread = hud::kRest;
	check((*find(Piece::What::Up)->color)[3] == 51, "at rest");
	state.spread = hud::kWidest;
	check((*find(Piece::What::Up)->color)[3] == 255, "at most");
}

}  // namespace

int main() {
	testMovies();
	testViews();
	testPages();
	testDrawing();
	testReticle();
	testPieces();
	return failures == 0 ? 0 : 1;
}
