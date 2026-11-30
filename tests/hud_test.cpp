// The HUD, with movies that are made here.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>
#include <string>

#include "formats/names.h"
#include "hud/hud.h"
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
	m.buttons = {{{.frames = 4, .layers = {}, .box = {}, .code = {}}, {{0x1000, heard.bytes}}}};
	m.main = {.frames = 1, .layers = {{1, {{0, 1, 0, 0}}}}, .box = {}, .code = {{0, -1, first.bytes}}};
	return m;
}

const std::vector<std::string> kBox{"hudSpinfobox_name1", "hudSpinfobox_name2", "hudSpinfobox_health1", "hudSpinfobox_health2", "hudSpinfobox_stance1", "hudSpinfobox_aistate2",
									"hudSpinfobox_concealment1", "hudSpinfobox_state", "valve_opState"};

formats::MovieLibrary library() {
	auto parsed = formats::parseMovies(built::library({film("spinfobox", kBox), film("actions", {"hudAction_desc1", "hudAction_actionBack1", "hudAction_actionBack2"}),
													   film("weaponinfobox", {"hudWeaponInfobox_ammocount", "hudWeaponInfobox_firemode"})}, {kFont}));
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

void testReticle() {
	const auto movies = library();
	const auto made = Hud::make(movies, nullptr);
	if (!made) {
		return;
	}
	State state;
	Facts facts;
	const auto go = [&](int steps, float push) {
		facts.push = push;
		for (int i = 0; i < steps; ++i) {
			(void)made->step(state, facts);
		}
		return state.spread;
	};
	check(near(go(10, 0), hud::kRest), "at rest");
	check(near(go(10, 1), hud::kRest + 3) && near(go(10, 0.5f), hud::kRest + 4.5f), "as fast as it is pushed");
	check(near(go(200, 1), hud::kWidest), "to its widest");
	check(near(go(10, 0), hud::kWidest) && near(go(10, 0), hud::kWidest - 3), "waits, and closes");
	check(near(go(200, 0), hud::kRest), "again");
	facts.player.posture = 2;
	check(near(go(200, 1), 11), "less far lying");
	facts.player.posture = 0;
	go(200, 1);
	facts.player.posture = 2;
	check(near(go(1, 1), hud::kWidest - 0.3f), "not at once");
	facts.player.posture = 99;
	go(1, 1);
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
	testReticle();
	testPieces();
	return failures == 0 ? 0 : 1;
}
