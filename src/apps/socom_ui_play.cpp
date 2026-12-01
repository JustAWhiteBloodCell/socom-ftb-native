// Plays movies of the interface without a window, for tools/harness/compare_ui_play.py.
//
// SCRIPT is a text file, read line by line:
//     host PREFIX            names that start with it and _ are the program's
//     give NAME VALUE        what one of those is
//     open MOVIE             its name without .swf. From the next step on it plays, after those that are open
//     session MOVIE          a movie that opens others itself. Then there is one "frame all" for each step
//     scripts               the menus' scripts of the disc run too, and the program is that of socom_menu. Then "host" is not needed
//     unlock SCRIPT NAMES   the script only sets these missions to be played
//     start SCRIPT          runs one to its end, with no movie open
//     call NAME ARGUMENT    as a movie calls the program of the scripts
//     finish won|left       back from the mission that is chosen on the map
//     ask NAME              prints a variable of the program
//     again                 a new program of scripts, with what is kept of the one before
//     hud                   the HUD of missions. Then there is one "frame all" for each step
//     fact WHAT VALUE       what it tells: health, posture, hidden and name, with mate. before for the teammate's, ammunition, mode, mission;
//                           objective and choice add one
//     page NAME             map, pause or playing
//     close                 the page has come to its end; when it is there, playing follows
//     step BITS              one frame of all, with conditions as a hexadecimal number
// After each step, for each movie: "frame" and its name, then one line for each draw as in socom_ui_shot, "call" for each call and "set" for each
// of the program's variables that the movie sets.
#include <zlib.h>

#include <cstdio>
#include <fstream>
#include <set>
#include <sstream>

#include "assets/interface.h"
#include "formats/names.h"
#include "hud/hud.h"
#include "menu.h"

using namespace socom;

namespace {

class ScriptHost final : public ui::Host, public ui::Outside {
public:
	std::set<std::string> prefixes;
	std::map<std::string, std::string> given;

	std::optional<ui::Value> get(std::string_view name) const override {
		if (!owns(name)) {
			return std::nullopt;
		}
		const auto found = given.find(std::string(name));
		return found == given.end() ? ui::Value{std::string{}} : ui::Value{found->second};
	}
	bool set(std::string_view name, const ui::Value &value) override {
		if (!owns(name)) {
			return false;
		}
		given[std::string(name)] = ui::toText(value);
		std::printf("set %.*s %s\n", static_cast<int>(name.size()), name.data(), ui::toText(value).c_str());
		return true;
	}
	void call(std::string_view command, std::string_view argument) override {
		std::printf("call %.*s %.*s\n", static_cast<int>(command.size()), command.data(), static_cast<int>(argument.size()), argument.data());
	}

private:
	bool owns(std::string_view name) const {
		const std::size_t end = name.find('_');
		return end != std::string_view::npos && prefixes.contains(std::string(name.substr(0, end)));
	}
};

void print(const std::vector<ui::Draw> &draws) {
	for (const ui::Draw &draw : draws) {
		std::printf("%d %d %d %d %d", draw.texture ? static_cast<int>(*draw.texture) : -1, draw.color[0], draw.color[1], draw.color[2], draw.color[3]);
		for (const ui::Vertex &v : draw.vertices) {
			std::printf(" %.3f %.3f", static_cast<double>(v.x), static_cast<double>(v.y));
		}
		std::printf("\n");
	}
}

int fail(const std::string &what) {
	std::fprintf(stderr, "%s\n", what.c_str());
	return 1;
}

}  // namespace

int main(int argc, char **argv) {
	if (argc != 4) {
		return fail("usage: socom_ui_play IMAGE LIBRARY SCRIPT");
	}
	auto image = disc::openDisc(argv[1]);
	auto tree = image ? vfs::IsoTree::open(std::move(*image)) : std::unexpected(image.error());
	if (!tree) {
		return fail(tree.error().message);
	}
	const auto entry = assets::loadMovies(*tree, argv[2]);
	const auto texts = assets::loadTexts(*tree);
	if (!entry || !texts) {
		return fail((!entry ? entry.error() : texts.error()).message);
	}
	std::ifstream script(argv[3]);
	if (!script) {
		return fail("no such script");
	}
	struct Open {
		std::string name;
		ui::Player player;
		ui::PlayerState state;
	};
	std::vector<Open> open;
	const ui::Session session(*entry, &*texts);
	std::optional<ui::SessionState> together;
	ScriptHost host;
	std::optional<formats::Program> scripts;
	std::vector<formats::MissionCard> missions;
	std::map<std::uint32_t, assets::Team> teams;
	std::vector<assets::Variable> variables;
	assets::Armory armory;
	std::optional<apps::MenuProgram> program;
	std::optional<hud::Hud> hud;
	hud::State hudState;
	hud::Facts facts;
	std::string line;
	while (std::getline(script, line)) {
		std::istringstream words(line);
		std::string kind, what, value;
		words >> kind >> what;
		words.get();
		std::getline(words, value);
		if (kind == "host") {
			host.prefixes.insert(what);
		} else if (kind == "give") {
			host.given[what] = value;
			if (program) {
				program->set(what, value);
			}
		} else if (kind == "hud") {
			auto made = hud::Hud::make(*entry, &*texts);
			if (!made) {
				return fail(made.error().message);
			}
			hud = std::move(*made);
		} else if (kind == "fact") {
			const bool mate = what.starts_with("mate.");
			hud::Who &who = mate ? facts.mate : facts.player;
			const std::string one = mate ? what.substr(5) : what;
			if (one == "name") {
				who.name = value;
			} else if (one == "health") {
				who.health = std::stof(value);
			} else if (one == "hidden") {
				who.hidden = std::stof(value);
			} else if (one == "posture") {
				who.posture = std::stoi(value);
			} else if (one == "ammunition") {
				facts.ammunition = value;
			} else if (one == "mission") {
				facts.mission = value;
			} else if (one == "objective") {
				facts.objectives.push_back({{}, value, false, false, {}});
			} else if (one == "choice") {
				facts.choices.push_back(value);
			} else if (one == "mode") {
				facts.fireMode = std::stoi(value);
			} else {
				return fail("script: " + line);
			}
		} else if (kind == "close") {
			hud::Hud::close(hudState);
		} else if (kind == "page") {
			hud::Hud::show(hudState, what == "map" ? hud::Page::Map : what == "pause" ? hud::Page::Pause : hud::Page::Playing, facts);
		} else if (kind == "scripts") {
			auto loaded = assets::loadProgram(*tree, "PSP_GAME/USRDIR/RUN/UI_FLASH/UI_FLASH.ZDB");
			auto list = assets::loadMissions(*tree);
			auto all = assets::loadTeams(*tree);
			auto start = assets::loadVariables(*tree);
			auto stock = assets::loadArmory(*tree);
			if (!start || !stock) {
				return fail((!start ? start.error() : stock.error()).message);
			}
			armory = std::move(*stock);
			variables = std::move(*start);
			if (!loaded || !list || !all) {
				return fail((!loaded ? loaded.error() : !list ? list.error() : all.error()).message);
			}
			scripts = std::move(*loaded);
			missions = std::move(*list);
			teams = std::move(*all);
			program.emplace(apps::Worlds{&*scripts, nullptr, &missions, &*texts, &teams, &variables, &armory});
		} else if (kind == "unlock") {
			// In place of what the script does, as tools/harness/compare_ui_session.py writes into the game's.
			const auto found = scripts ? std::ranges::find(scripts->scripts, formats::nameHash(what), &formats::Script::name) : std::vector<formats::Script>::iterator{};
			if (!scripts || found == scripts->scripts.end() || found->blocks.empty()) {
				return fail("no script " + what);
			}
			std::istringstream names(value);
			auto &commands = found->blocks.front().commands;
			commands.clear();
			for (std::string mission; names >> mission;) {
				formats::Command command;
				command.number = static_cast<std::uint16_t>(formats::Op::Region);
				command.operands = {formats::nameHash(mission), 0xFFFFFFFF, 1};
				commands.push_back(std::move(command));
			}
		} else if (kind == "start") {
			if (!program) {
				return fail("no scripts");
			}
			program->call("zanim_Play", what);
			ui::SessionState nothing;
			for (int i = 0; i < 600 && !program->scripts().threads.empty(); ++i) {
				program->step(session, nothing);
			}
		} else if (kind == "call") {
			if (!program) {
				return fail("no scripts");
			}
			program->call(what, value);
		} else if (kind == "finish") {
			if (!program || !together) {
				return fail("no scripts, or no session");
			}
			program->finish(what == "won" ? apps::MenuProgram::Over::Won : apps::MenuProgram::Over::Left, *together);
		} else if (kind == "again") {
			const auto kept = program ? apps::loadCampaign(apps::saveCampaign(program->campaign(), "disc"), "disc") : std::unexpected(std::string("no scripts"));
			if (!kept) {
				return fail(kept.error());
			}
			program.emplace(apps::Worlds{&*scripts, nullptr, &missions, &*texts, &teams, &variables, &armory});
			program->resume(*kept);
		} else if (kind == "ask") {
			std::printf("value %s %s\n", what.c_str(), program ? ui::toText(program->get(what).value_or(ui::Value{std::string{}})).c_str() : "");
		} else if (kind == "session") {
			together.emplace();
			if (!session.open(*together, what)) {
				return fail("no movie " + what);
			}
		} else if (kind == "open") {
			const std::string name = what + ".swf";
			const auto hash = static_cast<std::uint32_t>(crc32_z(0, reinterpret_cast<const Bytef *>(name.data()), name.size()));
			const auto movie = std::ranges::find(entry->movies, hash, &formats::Movie::hash);
			if (movie == entry->movies.end()) {
				return fail("no movie " + what);
			}
			open.push_back({what, ui::Player(*entry, *movie, &*texts), {}});
		} else if (kind == "step") {
			const auto pressed = static_cast<std::uint32_t>(std::stoul(what, nullptr, 16));
			if (hud) {
				if (hudState.closed) {
					hud::Hud::show(hudState, hud::Page::Playing, facts);
				}
				const auto draws = hud->step(hudState, facts, {.pressed = pressed});
				if (!draws) {
					return fail(draws.error().message);
				}
				std::printf("frame all\n");
				print(*draws);
			}
			if (together) {
				const auto draws = program ? session.step(*together, pressed, *program) : session.step(*together, pressed, host);
				const auto again = session.load(session.save(*together));
				if (!again || *again != *together) {
					return fail("the state did not come back: " + (again ? std::string("it differs") : again.error()));
				}
				if (!draws) {
					return fail(draws.error().message);
				}
				std::printf("frame all\n");
				print(*draws);
				if (program) {
					program->step(session, *together);
				}
			}
			for (auto &[name, player, state] : open) {
				player.advance(state);
				const auto draws = player.draw(state, host);
				if (!draws) {
					return fail(draws.error().message);
				}
				std::printf("frame %s\n", name.c_str());
				print(*draws);
				player.act(state, pressed, host);
				// What is saved has to come back as it was.
				const auto again = player.load(player.save(state));
				if (!again || *again != state) {
					return fail(name + ": the state did not come back: " + (again ? std::string("it differs") : again.error()));
				}
			}
		} else {
			return fail("script: " + line);
		}
	}
	if (program) {
		for (const auto &[what, times] : program->undone()) {
			std::printf("call %s\n", what.c_str());
		}
	}
	for (const auto &[name, player, state] : open) {
		std::printf("problems %s %u\n", name.c_str(), state.problems);
	}
	return 0;
}
