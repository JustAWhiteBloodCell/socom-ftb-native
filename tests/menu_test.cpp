// What menus get from the program, and what is pressed without a hand.
#include <algorithm>
#include <cstdio>
#include <string>

#include "apps/menu.h"
#include "apps/screen.h"
#include "formats/names.h"
#include "movie_builder.h"

using namespace socom;
using apps::MenuProgram;
using apps::parsePress;

namespace {

int failures = 0;

void check(bool ok, const std::string &what) {
	if (!ok) {
		std::fprintf(stderr, "FAILED: %s\n", what.c_str());
		++failures;
	}
}

void testVariables() {
	MenuProgram program;
	check(!program.get("loc_x") && !program.get("valve") && !program.get("Valve_x"), "the movie's own");
	check(!program.set("loc_x", 1.0) && program.values().size() == 12, "and not kept");
	check(program.get("valve_x") == ui::Value{0.0} && program.get("uivar_x") == ui::Value{std::string{}}, "nothing yet");
	check(program.set("valve_x", 3.0) && program.get("valve_x") == ui::Value{3.0}, "kept");
	check(program.get("uivar_MUSIC_VOLUME") == ui::Value{85.0}, "an option");
	const formats::MovieLibrary none;
	const ui::Session session(none, nullptr);
	ui::SessionState menus;
	for (int i = 0; i < 90; ++i) {
		program.step(session, menus);
	}
	check(ui::toText(*program.get("game_time")) == "1.5", "seconds");
	program.step(session, menus);
	check(ui::toText(*program.get("game_time")) == "1.517", "to a thousandth");
	for (int i = 0; i < 6000; ++i) {
		program.set("uivar_" + std::to_string(i), 1.0);
	}
	check(program.values().size() == 4096 && program.set("valve_x", 4.0) && program.get("valve_x") == ui::Value{4.0}, "not without end");
}

void testCalls() {
	MenuProgram program;
	program.call("game_Films", ".A");
	program.call("game_Films", ".A");
	program.call("game_Memcard", "");
	check(program.undone().size() == 2 && program.undone().at("game_Films .A") == 2 && program.undone().contains("game_Memcard"), "counted");
	for (int i = 0; i < 1000; ++i) {
		program.call("zanim_Play", std::to_string(i));
	}
	check(program.undone().size() == 512, "not without end");
}

constexpr std::uint32_t kMovieA = 0x1111, kMovieB = 0x2222;

formats::Command command(formats::Op op, const std::vector<std::uint32_t> &operands) {
	formats::Command out;
	out.number = static_cast<std::uint16_t>(op);
	out.operands = operands;
	return out;
}

// One script with these commands. Its symbols are NA, its name, and the names that follow.
formats::Script makeScript(const std::string &name, std::vector<formats::Command> commands, const std::vector<std::string> &symbols = {}, bool starts = false) {
	formats::Script out{formats::nameHash(name), starts, {formats::nameHash("NA"), formats::nameHash(name)}, {}};
	for (const std::string &symbol : symbols) {
		out.symbols.push_back(formats::nameHash(symbol));
	}
	out.blocks.push_back({0, true, std::move(commands)});
	return out;
}

formats::MovieLibrary twoMovies() {
	formats::MovieLibrary out;
	out.movies.resize(2);
	out.movies[0].hash = kMovieA;
	out.movies[1].hash = kMovieB;
	for (formats::Movie &movie : out.movies) {
		movie.main.frames = 1;
	}
	return out;
}

std::size_t countOpen(const ui::SessionState &menus, std::uint32_t hash) {
	return static_cast<std::size_t>(std::ranges::count(menus.open, hash, &ui::OpenMovie::hash));
}

void testScripts() {
	using formats::Op;
	const formats::MovieLibrary library = twoMovies();
	const ui::Session session(library, nullptr);
	formats::Program menus, films;
	menus.scripts.push_back(makeScript("Begin", {command(Op::FlashPlay, {kMovieA})}, {}, true));
	menus.scripts.push_back(makeScript("Swap", {command(Op::FlashStop, {kMovieA}), command(Op::FlashPlay, {kMovieB}), command(Op::FlashPlay, {0x3333})}));
	menus.scripts.push_back(makeScript("Set", {command(Op::Valve, {2, 9, 0x20B}), command(Op::Program, {3}), command(Op::Program, {4}), command(static_cast<Op>(0x59), {})}, {"x", "ProfileHandler", "Nobody knows"}));
	menus.scripts.push_back(makeScript("Film", {command(Op::Program, {2, 3}), command(Op::Program, {4, 0})}, {"SetMission", "ui_movie", "SwitchMenu"}));
	menus.scripts.push_back(makeScript("Wait", {command(Op::Wait, {0x10, 999})}));
	menus.scripts.push_back(makeScript("Away", {command(Op::Program, {2, 3}), command(Op::Program, {4, 0})}, {"SetMission", "nowhere", "SwitchMenu"}));
	films.scripts.push_back(makeScript("Back", {command(Op::Program, {2, 3}), command(Op::Program, {4, 0})}, {"SetMission", "ui", "SwitchMenu"}, true));
	MenuProgram program({&menus, &films});
	ui::SessionState state;
	program.enter(&menus, state);
	program.step(session, state);
	check(state.open.size() == 1 && countOpen(state, kMovieA) == 1, "what starts by itself");
	program.call("zanim_Play", "Swap");
	program.step(session, state);
	check(state.open.size() == 1 && countOpen(state, kMovieB) == 1, "one closed, another opened");
	check(program.undone().size() == 1 && program.undone().contains("missing_movie 00003333"), "and one that is not there");
	program.call("zanim_Play", "Set");
	program.step(session, state);
	check(program.get("valve_x") == ui::Value{9.0}, "a script's variable");
	check(program.undone().contains("script call ProfileHandler") && program.undone().contains("script command 00000059") && program.undone().size() == 4, "what is not done");
	program.call("zanim_Play", "Nothing");
	check(program.undone().contains("zanim_Play Nothing"), "no such script");
	program.call("zanim_Play", "Wait");
	program.call("zanim_Play", "Film");
	program.step(session, state);
	check(state.open.empty() && program.scripts().threads.size() == 1 && program.get("valve_x") == ui::Value{9.0}, "another world, with the same variables");
	program.step(session, state);
	program.step(session, state);
	check(countOpen(state, kMovieA) == 1, "and back");
	program.call("zanim_Play", "Away");
	program.step(session, state);
	check(countOpen(state, kMovieA) == 1 && program.undone().contains("script call SwitchMenu to a world that is not here"), "a world that is not here");

	// A film: its path is in the command, from the third byte of the sixteenth operand on.
	const auto filmOf = [](std::string_view path) {
		std::vector<std::uint32_t> operands(16 + path.size() / 4 + 2);
		operands[0] = 2;
		for (std::size_t i = 0; i < path.size(); ++i) {
			const std::size_t at = 62 + i;
			operands[at / 4] |= static_cast<std::uint32_t>(static_cast<unsigned char>(path[i])) << (8 * (at % 4));
		}
		return command(Op::Program, operands);
	};
	formats::Program world;
	world.scripts.push_back(makeScript("Two", {filmOf("run/a.pmf"), filmOf("run/B_2.pmf"), command(Op::FlashPlay, {kMovieA})}, {"PlayMPEG"}));
	std::vector<std::uint32_t> endless(40, 0x61616161);
	endless[0] = 2;
	world.scripts.push_back(makeScript("Bad", {filmOf("run/../a.pmf"), filmOf("run a"), filmOf(""), command(Op::Program, {2}), command(Op::Program, endless), command(Op::FlashPlay, {kMovieB})}, {"PlayMPEG"}));
	for (const bool shows : {false, true}) {
		MenuProgram one({&world, nullptr});
		if (shows) {
			one.showFilms();
		}
		ui::SessionState open;
		one.enter(&world, open);
		one.endFilm();
		one.call("zanim_Play", "Two");
		one.step(session, open);
		if (!shows) {
			check(!one.film() && countOpen(open, kMovieA) == 1 && one.undone().at("script call PlayMPEG") == 2, "films are left out where nobody shows them");
			continue;
		}
		check(one.film() == "run/a.pmf" && open.open.empty(), "a film is asked for");
		one.step(session, open);
		check(one.film() == "run/a.pmf", "and waited for");
		one.endFilm();
		one.step(session, open);
		check(one.film() == "run/B_2.pmf" && open.open.empty(), "then the next");
		one.endFilm();
		one.step(session, open);
		check(!one.film() && countOpen(open, kMovieA) == 1, "and what follows");
		one.call("zanim_Play", "Bad");
		one.step(session, open);
		check(!one.film() && countOpen(open, kMovieB) == 1 && one.undone().at("script call PlayMPEG") == 5, "no path that could be one");
		one.call("zanim_Play", "Two");
		one.step(session, open);
		one.enter(&world, open);
		check(!one.film(), "not into another world");
	}

	// Variables have 24 bits, whatever a movie sets.
	program.set("valve_x", std::string("200"));
	check(program.scripts().variable(formats::nameHash("x")) == 200, "from a text");
	program.set("valve_x", -5.0);
	check(program.get("valve_x") == ui::Value{0.0}, "not below 0");
	program.set("valve_x", 1e300);
	check(program.get("valve_x") == ui::Value{16777215.0}, "nor too much");
}

void testMap() {
	using formats::Op;
	formats::Program scripts;
	scripts.scripts.push_back(makeScript("Open", {command(Op::Region, {formats::nameHash("One"), 0xFFFFFFFF, 1}), command(Op::Region, {formats::nameHash("Two"), 0xFFFFFFFF, 2}),
												  command(Op::Region, {formats::nameHash("Two"), 2, 0xFF}), command(Op::Region, {formats::nameHash("Four"), 3, 0xFF}), command(Op::Region, {1})}, {"two", "four"}));
	const formats::MovieLibrary library = twoMovies();
	const ui::Session session(library, nullptr);
	ui::SessionState state;
	const std::vector<formats::MissionCard> cards{{formats::nameHash("One"), 7, 0xA1, 0xA2, 0xA3, 0xA4, 0xA5, 0x77, {{-50, 0xA6, 0, 0}, {0, 0xA7, 0, 0}, {200, 0xA8, 0x78, 0xA9}}},
		{formats::nameHash("Two"), 7, 0xA1, 0xA1, 0xA1, 0xA1, 0, 0, {}}, {formats::nameHash("Three"), 7, 0xA1, 0xA1, 0xA1, 0xA1, 0, 0, {}}};
	const auto texts = formats::Texts::parse(built::texts({{0xA1, "TITLE"}, {0xA2, "LONG"}, {0xA3, "LAND"}, {0xA4, "WHAT"}, {0xA5, "DO"}, {0xA6, "NOTHING"}, {0xA7, "LITTLE"}, {0xA8, "MORE"}, {0xA9, "SEEN"}, {0x1E959D0D, "UP1"}, {0x40D0E5B0, "DOWN1"}, {0x4F0A371F, "DOWN3"}, {0x64A9E5B8, "BEST"}, {0x708248FB, "UP3"}, {0x7638F626, "DOWN2"}, {0xA19ADA54, "WORSE"}, {0xB2908CCA, "FINE"}, {0xB716FD38, "SAME"}, {0xC1467DE9, "UP2"}, {0xC39CA2FE, "MIDDLING"}, {0xEFD5D065, "BAD"}}));
	check(texts.has_value(), "texts");
	assets::Team team;
	team[1].items = {0x11, 0, 0x13, 0, 0, 0, 0x16, 0};
	const std::map<std::uint32_t, assets::Team> teams{{formats::nameHash("One"), team}};
	const std::vector<assets::Variable> variables{{formats::nameHash("gv_start"), 7, true}, {formats::nameHash("passing"), 1, false}};
	assets::Armory stock;
	stock.firearms.weapons.resize(2);
	stock.firearms.weapons[0].name = 0x11;
	stock.firearms.weapons[0].text = 0xA9;
	stock.firearms.weapons[1].name = 0x13;
	stock.firearms.weapons[1].text = 0xA5;
	stock.firearms.weapons[1].magazines = 3;
	stock.firearms.attachments = {{0x16, formats::kScope, 0, 0, 0xA3}};
	MenuProgram program({&scripts, nullptr, &cards, texts ? &*texts : nullptr, &teams, &variables, &stock});
	check(program.get("valve_gv_start") == ui::Value{7.0}, "variables start");
	const auto info = [&](const char *what) { return ui::toText(*program.get(std::string("MissionInfo_") + what)); };
	const auto now = [&] { return ui::toText(*program.get("OpsMap_CurrentSelection")) + ui::toText(*program.get("OpsMap_PreviousSelection")); };
	for (const char *what : {"One 0", "Two 1", "Three 2"}) {
		program.call("OpsMap_SetMission", what);
	}
	for (const char *what : {"0 R 1", "0 L 2", "1 L 0"}) {
		program.call("OpsMap_SetNeighbor", what);
	}
	check(now() == "00" && ui::toText(*program.get("OpsMap_Status0")) == "0" && ui::toText(*program.get("OpsMap_Status9")).empty(), "at first");
	program.call("OpsMap_GoRight", "");
	check(now() == "00", "not onto a locked one");
	check(info("Name").empty(), "nor of one that is locked");
	program.call("zanim_Play", "Open");
	program.step(session, state);
	check(ui::toText(*program.get("OpsMap_Status0")) == "1" && ui::toText(*program.get("OpsMap_Status1")) == "2" && ui::toText(*program.get("OpsMap_Status2")) == "0", "how far they are");
	check(info("Name") == "TITLE" && info("Terrain") == "LAND" && info("Description") == "WHAT" && info("totalCE").empty() && info("Other").empty(), "what is told of a mission");
	check(info("LongDescription") == "LONG" && info("DeployText") == "DO" && info("IntelDossier") == "LITTLE" && info("IntelTextureCaption").empty(), "and before it");
	check(ui::toText(*program.get("game_playerLI")) == "BAD" && ui::toText(*program.get("game_playerCE")) == "0", "of a new profile");
	check(program.pictures().shown.empty(), "no pictures");
	program.call("MissionInfo_SetMapTexture", "a.dds");
	const apps::MenuProgram::Pictures one{formats::nameHash("One"), {{formats::nameHash("a.dds"), 0x77}}};
	check(program.pictures() == one, "a picture");
	program.call("MissionInfo_SetIntelTexture", "b.dds");
	check(program.pictures() == one && program.undone().contains("MissionInfo_SetIntelTexture b.dds"), "none of the intel");
	apps::Campaign known = program.campaign();
	for (const auto &[influence, word] : {std::pair{-1, "WORSE"}, {0, "BAD"}, {199, "BAD"}, {200, "MIDDLING"}, {400, "FINE"}, {599, "FINE"}, {600, "BEST"}}) {
		known.influence = influence;
		program.resume(known);
		check(ui::toText(*program.get("game_playerLI")) == word, std::string("what an influence is called: ") + word);
	}
	known.influence = 199;
	program.resume(known);
	check(info("IntelDossier") == "LITTLE", "just not");
	known.influence = 200;
	program.resume(known);
	check(program.get("valve_PLAYER_LI") == ui::Value{200.0}, "for the movie of the intel");
	program.call("MissionInfo_SetIntelTexture", "b.dds");
	check(info("IntelDossier") == "MORE" && info("IntelTextureCaption") == "SEEN" && program.pictures().shown.at(formats::nameHash("b.dds")) == 0x78, "more intel");
	const auto armory = [&](const char *what) { return ui::toText(*program.get(std::string("armory_") + what)); };
	program.set("valve_UiCharSet", 2.0);
	program.call("armory_UpdateArmory", "");
	check(armory("primaryWeaponName").empty(), "not what is being changed");
	program.set("valve_ArmorySelDir", 2.0);
	program.call("armory_UpdateArmory", "");
	check(armory("primaryWeaponName") == "SEEN" && armory("secondaryWeaponName").empty() && armory("equipName1") == "DO" && armory("quantityEq1") == "x 3" && armory("quantityEq2").empty() && armory("primAttachName2") == "LAND", "what the second has");
	program.set("valve_UiCharSet", 1.0);
	program.call("armory_UpdateArmory", "");
	check(armory("primaryWeaponName").empty() && armory("equipName1").empty() && armory("primAttachName2").empty(), "and the first");
	for (const double nobody : {0.0, 5.0}) {
		program.set("valve_UiCharSet", nobody);
		program.call("armory_UpdateArmory", "");
	}
	check(program.undone().at("armory_UpdateArmory") == 3, "what is not done is told");
	program.call("MissionInfo_Term", "");
	check(program.pictures().shown.empty(), "gone");
	check(program.get("valve_two") == ui::Value{2.0} && program.get("valve_four") == ui::Value{0.0} && program.undone().size() == 3, "into a variable");
	program.call("OpsMap_GoRight", "");
	check(now() == "10", "moved");
	check(info("Name").empty(), "not of one that is made up as it comes");
	program.call("OpsMap_AcknowledgeSelectionChange", "");
	program.call("OpsMap_GoUp", "");
	check(now() == "11", "nothing that way");
	program.call("OpsMap_GoLeft", "");
	program.call("OpsMap_GoLeft", "");
	check(now() == "01", "back, and not further");
	check(!program.takeStarted(), "no mission yet");
	program.call("game_LaunchCurrentMission", "");
	check(program.takeStarted() == formats::nameHash("One") && !program.takeStarted(), "a mission, once");
	check(program.get("valve_ui_mission_over") == ui::Value{0.0}, "no mission before");
	ui::SessionState open;
	session.open(open, 0x11223344u);
	program.finish(MenuProgram::Over::Won, open);
	check(open.open.empty() && program.get("valve_ui_mission_over") == ui::Value{1.0} && program.get("valve_gv_MissionNum") == ui::Value{0.0} && program.get("valve_gv_MissionType") == ui::Value{1.0}, "back, from one without a number");
	program.call("OpsMap_SetMission", "P2c 0");
	program.finish(MenuProgram::Over::Left, open);
	check(program.get("valve_ui_mission_over") == ui::Value{4.0} && program.get("valve_gv_MissionNum") == ui::Value{23.0}, "and from one with");
	check(program.get("valve_MissionRedeploy") == ui::Value{0.0}, "not again");
	check(program.get("game_playerCE") == ui::Value{0.0} && info("earnedCE").empty(), "nothing earned yet");
	program.finish(MenuProgram::Over::Lost, open, apps::MissionResult{100, 1, 0});
	check(program.get("game_playerCE") == ui::Value{0.0} && info("earnedCE").empty(), "nor in one that is lost");
	program.finish(MenuProgram::Over::Won, open, apps::MissionResult{100, 1, 0});
	program.finish(MenuProgram::Over::Won, open, apps::MissionResult{30, 1, 0});
	check(program.get("game_playerCE") == ui::Value{130.0} && info("earnedCE") == "30" && program.campaign().equity == 130, "command equity");
	// What the page of results shows: counts, done of all, and grades as letters.
	apps::MissionResult counted{0, 1, 0};
	counted.statistics.counts[5] = 9;
	counted.statistics.crosstalk = {0, 1};
	counted.statistics.grades = {47, 100, 74, 25, 24};
	program.finish(MenuProgram::Over::Won, open, counted);
	check(program.get("uivar_StatTotalKills") == ui::Value{std::string("9")} && program.get("uivar_StatTCMUsage") == ui::Value{std::string("0")}, "counts");
	check(program.get("uivar_StatCrosstalkObjectivesComplete") == ui::Value{std::string("0/1")}, "done of all");
	const auto letters = std::string(1, ui::toText(*program.get("uivar_StatStealthPct"))[0]) + ui::toText(*program.get("uivar_StatAccuracyPct")) + ui::toText(*program.get("uivar_StatTeamworkPct")) +
						 ui::toText(*program.get("uivar_StatObjectivesPct")) + ui::toText(*program.get("uivar_StatOverallPct"));
	check(letters == "CABCD", "grades as letters");
	program.finish(MenuProgram::Over::Won, open);
	check(program.get("game_playerCE") == ui::Value{130.0} && info("earnedCE").empty() && info("earnedLI").empty(), "not known");
	// The word for the influence earned, at the limits of each.
	std::vector<std::string> words;
	for (const std::int32_t influence : {-50, -49, -21, -20, -1, 0, 1, 20, 21, 50, 51, 999}) {
		program.finish(MenuProgram::Over::Won, open, apps::MissionResult{0, 1, influence});
		words.push_back(info("earnedLI"));
	}
	check(words == std::vector<std::string>{"DOWN3", "DOWN2", "DOWN2", "DOWN1", "DOWN1", "SAME", "UP1", "UP1", "UP2", "UP2", "UP3", "UP3"}, "the word for the influence earned");
	program.finish(MenuProgram::Over::Lost, open, apps::MissionResult{0, 1, 30});
	check(info("earnedLI").empty(), "none for one that is lost");
	program.finish(MenuProgram::Over::Won, open, apps::MissionResult{0xFFFFFFFF, 1, 0});
	check(program.get("game_playerCE") == ui::Value{16777215.0}, "no more than so much");

	program.finish(MenuProgram::Over::Lost, open);
	check(program.get("valve_ui_mission_over") == ui::Value{2.0}, "and one that is lost");

	// To play again: one is won, and then more.
	program.call("OpsMap_SetMission", "One 0");
	const auto list = [&](const char *what) { return ui::toText(*program.get(std::string("ListMission_") + what)); };
	check(list("Count") == "1" && list("Name_1").empty(), "the one that was won, not seen yet");
	program.call("game_RegisterList", "ListMission 2");
	program.call("ListMission_ResetSelection", "");
	check(list("Name_1") == "TITLE" && list("Name_2").empty() && list("AbsoluteSelection") == "2" && info("Name") == "TITLE", "its name and place");
	check(list("NextSelection") == "1" && list("PreviousSelection") == "1" && list("Name_0").empty() && list("Name_3").empty() && list("Other").empty(), "nowhere to go");
	program.set("valve_MissionRedeploy", 1.0);
	program.call("OpsMap_SetMission", "Two 1");
	program.call("game_LaunchCurrentMission", "");
	check(program.takeStarted() == formats::nameHash("Two"), "it is started");
	program.finish(MenuProgram::Over::Won, open, apps::MissionResult{50, 1, 0});
	check(program.get("valve_MissionRedeploy") == ui::Value{1.0} && info("earnedCE").empty(), "again, for nothing");
	apps::Campaign all = program.campaign();
	for (const char *name : {"One", "Two", "Three"}) {
		all.regions[formats::nameHash(name)] = 2;
	}
	MenuProgram whole({&scripts, nullptr, &cards, texts ? &*texts : nullptr, &teams, &variables});
	whole.resume(all);
	for (const char *what : {"One 0", "Two 1", "Three 2"}) {
		whole.call("OpsMap_SetMission", what);
	}
	whole.call("game_RegisterList", "ListMission 2");
	const auto of = [&](const char *what) { return ui::toText(*whole.get(std::string("ListMission_") + what)); };
	check(of("Count") == "3" && of("NextSelection") == "2" && of("AbsoluteSelection") == "2" && of("NextSelection") == "2" && of("AbsoluteSelection") == "3" && of("NextSelection") == "2", "down, and the list moves");
	check(of("PreviousSelection") == "1" && of("PreviousSelection") == "1" && of("AbsoluteSelection") == "1" && of("PreviousSelection") == "1", "and up");
	for (const char *bad : {"ListMission", "ListMission 0", "ListMission 99999", "ListMission x", "Other 2"}) {
		whole.call("game_RegisterList", bad);
	}
	check(whole.undone().size() == 5, "lists that cannot be");
	// Where one was won the map has one that is made up, by when it is started. It earns, and unlocks nothing.
	whole.set("valve_MissionRedeploy", 0.0);
	whole.call("OpsMap_SetMission", "One 0");
	whole.step(session, open);
	whole.call("game_LaunchCurrentMission", "");
	const auto seed = whole.dynamic();
	check(whole.takeStarted() == formats::nameHash("One") && seed.has_value(), "one that is made up");
	whole.step(session, open);
	whole.call("game_LaunchCurrentMission", "");
	check(whole.takeStarted() && whole.dynamic() && whole.dynamic() != seed, "and another the next time");
	// What the map and the lobby tell of one: its first primary objective's title, the descriptions of those after dashes, and the place's terrain.
	formats::Mission all2;
	all2.tasks.resize(1);
	all2.tasks[0].kind = 3;
	all2.objectives.resize(2);
	all2.objectives[0].primary = all2.objectives[0].fromStart = true;
	all2.objectives[0].sets = {{0}};
	all2.objectives[1].primary = all2.objectives[1].last = true;
	std::vector<formats::ObjectiveText> said(2);
	said[0].title = 0xA4;
	said[0].description = 0xA5;
	said[1].title = 0xA6;
	const std::map<std::uint32_t, assets::Offer> offers{{formats::nameHash("One"), {all2, said}}};
	MenuProgram offering({&scripts, nullptr, &cards, texts ? &*texts : nullptr, &teams, &variables, nullptr, &offers});
	offering.resume(all);
	offering.call("OpsMap_SetMission", "One 0");
	const auto told = [&](const char *what) { const auto value = offering.get(std::string("MissionInfo_") + what); return value ? ui::toText(*value) : std::string(); };
	check(told("Name") == "WHAT" && told("Description") == "-DO" && told("LongDescription") == "-DO" && told("Terrain") == "LAND", "a made-up one is told of");
	offering.call("MissionInfo_SetMapTexture", "mission_briefing.dds");
	check(offering.pictures().shown.size() == 1 && offering.pictures().shown.begin()->second == 0x77, "with the picture of the story's mission there");
	offering.step(session, open);
	offering.call("game_LaunchCurrentMission", "");
	check(offering.takeStarted() == formats::nameHash("One") && offering.dynamic(), "and started");
	const auto before = ui::toNumber(*whole.get("game_playerCE"));
	whole.finish(MenuProgram::Over::Won, open, apps::MissionResult{7, 1, 0});
	check(whole.get("valve_gv_MissionType") == ui::Value{0.0} && ui::toNumber(*whole.get("game_playerCE")) == std::min(before + 7, 16777215.0), "won");
	whole.set("valve_MissionRedeploy", 0.0);
	// A place that is locked has none.
	apps::Campaign locked = whole.campaign();
	locked.regions[formats::nameHash("One")] = 0;
	whole.resume(locked);
	whole.call("OpsMap_SetMission", "One 0");
	whole.call("game_LaunchCurrentMission", "");
	check(!whole.takeStarted() && !whole.dynamic() && whole.undone().contains("game_LaunchCurrentMission"), "one that is not there");
	whole.step(session, open);
	check(whole.get("valve_ui_mission_over") == ui::Value{4.0}, "is left at once");
	program.set("valve_gv_start", 9.0);
	program.set("valve_passing", 8.0);
	program.set("uivar_MUSIC_VOLUME", std::string("40"));
	program.set("uivar_TOLD", std::string("x"));
	const apps::Campaign kept = program.campaign();
	check(kept.variables.size() == 1 && kept.variables.at(formats::nameHash("gv_start")) == 9 && kept.options.size() == 5 && kept.options.at("uivar_MUSIC_VOLUME") == 40.0, "what is kept");
	MenuProgram later({&scripts, nullptr, &cards, texts ? &*texts : nullptr, &teams, &variables});
	apps::Campaign more = kept;
	more.variables[formats::nameHash("passing")] = 5;
	more.options["uivar_OTHER"] = 5;
	later.resume(more);
	later.call("OpsMap_SetMission", "One 0");
	check(later.get("valve_gv_start") == ui::Value{9.0} && later.get("valve_passing") == ui::Value{1.0} && later.get("uivar_MUSIC_VOLUME") == ui::Value{40.0} && ui::toText(*later.get("OpsMap_Status0")) == "1", "and taken up");
	check(ui::toText(*later.get("uivar_OTHER")).empty() && later.campaign() == kept, "nothing else");
	for (const char *bad : {"One", "One x", "One 256", "", "One -1"}) {
		program.call("OpsMap_SetMission", bad);
	}
	for (const char *bad : {"", "0 R", "0 RR 1", "0 R 999", "x R 1"}) {
		program.call("OpsMap_SetNeighbor", bad);
	}
	program.call("OpsMap_Other", "");
	check(program.undone().size() == 14, "what makes no sense is told");
}

void testEntry() {
	using apps::TextEntry;
	check(!TextEntry::parse("MAXCHAR(3) TITLE(x)") && !TextEntry::parse("") && !TextEntry::parse("UIVAR(") && !TextEntry::parse("UIVAR()"), "no variable");
	auto entry = TextEntry::parse("MAXCHAR(4) MAXBYTES(63) TITLE(What (is)) UIVAR(NAME) FORCETEXT");
	check(entry && entry->variable() == "NAME" && entry->forced() && entry->title() == "What (is", "what is asked");
	if (!entry) {
		return;
	}
	const auto type = [&](std::initializer_list<std::string_view> keys) {
		for (const std::string_view key : keys) {
			entry->press(key);
		}
		return entry->text();
	};
	check(type({"Q"}) == "q" && type({"LShift", "Q"}) == "qQ" && type({"Q"}) == "qQq", "shift, for one");
	check(type({"BackSpace", "BackSpace", "CapsLock", "1", "Q"}) == "q!Q" && type({"LShift", "Q"}) == "q!Qq", "caps, and shift with it");
	check(type({"Q"}) == "q!Qq", "no more than four");
	check(type({"CapsLock", "BackSpace", "Switch", "Q"}) == "q!Qä" && type({"BackSpace"}) == "q!Q", "the other alphabet, and back by a letter");
	check(type({"Switch", "Enter", "Exit", "Team", "Nothing", ""}) == "q!Q", "keys that write nothing");
	check(entry->label("Q")->letter == "q" && entry->label("BackSpace")->text == 0x3AC5D241 && entry->label("Space")->text != 0 && !entry->label("Nothing"), "what is on them");
	entry->set("a\xC3\xA4 long one");
	check(entry->text() == "a\xC3\xA4 l", "cut at a letter");
	entry->set("");
	entry->back();
	check(entry->text().empty(), "nothing to take away");
	auto few = TextEntry::parse("MAXCHAR(9) MAXBYTES(3) UIVAR(X)");
	few->set("\xC3\xA4\xC3\xA4");
	check(few->text() == "\xC3\xA4", "nor more bytes");
	check(TextEntry::parse("MAXCHAR(0) UIVAR(X)") && TextEntry::parse("MAXCHAR(99999999999999999999) UIVAR(X)"), "other numbers");

	MenuProgram program;
	program.set("uivar_PROFILENAMEVAR", std::string("Old"));
	check(program.get("skb_Q") == ui::Value{std::string{}}, "no keyboard");
	program.call("skb_InitExtended", "MAXCHAR(15) TITLE(T) UIVAR(PROFILENAMEVAR) FORCETEXT");
	check(program.get("skb_InputString") == ui::Value{std::string("Old")} && program.get("skb_TitleString") == ui::Value{std::string("T")} && program.get("skb_ForceText") == ui::Value{1.0} && program.get("skb_Q") == ui::Value{std::string("q")}, "begins with what there is");
	program.call("skb_ExecuteKey", "E");
	program.call("skb_Cancel", "");
	check(program.get("uivar_PROFILENAMEVAR") == ui::Value{std::string("Old")}, "not yet");
	program.call("skb_WriteUIVar", "");
	program.call("skb_Term", "");
	check(program.get("uivar_PROFILENAMEVAR") == ui::Value{std::string("Olde")} && program.campaign().name == "Olde" && program.undone().empty(), "written, and kept");
	MenuProgram other;
	other.resume(program.campaign());
	check(other.get("uivar_PROFILENAMEVAR") == ui::Value{std::string("Olde")}, "and comes back");
	program.call("game_Memcard", "Save");
	program.call("game_Memcard", "Load");
	check(program.takeKept() == std::vector{MenuProgram::Keep::Save, MenuProgram::Keep::Load} && program.takeKept().empty(), "save and load, once");
	// And as scripts do, where waiting needs nothing.
	using formats::Op;
	formats::Program scripts;
	scripts.scripts.push_back(makeScript("Keep", {command(Op::Program, {2, 0, 0, 0, 6}), command(Op::Program, {2, 0, 0, 0, 2}), command(Op::Program, {2, 0, 0, 0, 5}), command(Op::Program, {2, 0, 0, 0, 4}), command(Op::Program, {2, 0, 0, 0, 99}), command(Op::Program, {2})}, {"MemcardHandler"}));
	const formats::MovieLibrary none;
	const ui::Session session(none, nullptr);
	ui::SessionState open;
	MenuProgram asks({&scripts, nullptr});
	asks.enter(&scripts, open);
	asks.call("zanim_Play", "Keep");
	asks.step(session, open);
	asks.call("zanim_Play", "ResetCampaignData");
	check(asks.takeKept().size() == 4, "set aside before a reset");
	asks.call("zanim_Play", "Keep");
	asks.step(session, open);
	check(asks.takeKept() == std::vector{MenuProgram::Keep::Load, MenuProgram::Keep::Save, MenuProgram::Keep::Delete} && asks.undone().contains("script call MemcardHandler 99") && asks.undone().contains("script call MemcardHandler"), "asked by scripts");
}

void testPresses() {
	using Press = std::pair<std::uint32_t, std::uint32_t>;
	check(parsePress("100:down") == Press{100, ui::kDown} && parsePress("0:l+cross") == Press{0, ui::kLeftShoulder | ui::kCross}, "presses");
	for (const char *bad : {"", "100", ":down", "100:", "100:nothing", "100:down+", "100:+down", "x:down", "-1:down", "99999999999:down", "1 :down"}) {
		check(!parsePress(bad), std::string("no press: ") + bad);
	}
}

void testScreen() {
	apps::Screen screen;
	ui::Draw draw{};
	draw.texture = 7;  // that is not there
	draw.color = {1, 2, 3, 4};
	draw.vertices = {{0, 0, 0, 0}, {9600, 0, 1, 0}, {0, 5440, 0, 1}};
	for (int i = 0; i < 2; ++i) {
		const render::Scene scene = screen.scene({draw});
		check(scene.batches.size() == 1 && scene.vertices.size() == 3 && scene.indices.size() == 3 && scene.batches[0].count == 3, "only this picture's");
		check(scene.batches[0].material.texture == nullptr && scene.batches[0].material.flat && scene.batches[0].material.blend == render::Blend::Mix, "how");
		check(scene.vertices[0].position == std::array{-1.f, -1.f, 0.f} && scene.vertices[1].position == std::array{1.f, -1.f, 0.f} &&
				  scene.vertices[2].position == std::array{-1.f, 1.f, 0.f} && scene.vertices[2].color == draw.color, "where");
	}
	const std::vector<render::Vertex> over(4);
	const std::vector<std::uint32_t> order{0, 1, 2, 0, 2, 3};
	const render::Scene both = screen.scene({draw}, over, order);
	check(both.batches.size() == 2 && both.batches[1].first == 3 && both.batches[1].count == 6 && both.vertices.size() == 7 && both.indices[3] == 3 && both.indices[8] == 6 && both.batches[1].material.flat, "and what is over it");
}

void testSounds() {
	MenuProgram program;
	program.call("sound_Play", ".SLIDE");
	program.call("sound_Play", ".NEG");
	check(program.takeSounds() == std::vector<MenuProgram::Heard>{{MenuProgram::Heard::What::Play, formats::nameHash(".SLIDE")}, {MenuProgram::Heard::What::Play, formats::nameHash(".NEG")}} && program.takeSounds().empty() && program.undone().empty(), "sounds are handed over once");
	for (int i = 0; i < 1000; ++i) {
		program.call("sound_Play", ".SLIDE");
	}
	check(program.takeSounds().size() == 16, "and no more than so many");
}

}  // namespace

int main() {
	testVariables();
	testSounds();
	testCalls();
	testPresses();
	testEntry();
	testScripts();
	testMap();
	testScreen();
	return failures == 0 ? 0 : 1;
}
