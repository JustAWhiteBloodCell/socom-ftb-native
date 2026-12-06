// Plays the menus of Fireteam Bravo 2.
#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>

#include "armory.h"
#include "armory_models.h"
#include "game/open.h"
#include "team_soldier.h"
#include "assets/library.h"
#include "film/player.h"
#include "leaving.h"
#include "menu.h"
#include "menu_input.h"
#include "mission_run.h"
#include "overlay.h"
#include "overrides/open.h"
#include "platform/controls.h"
#include "platform/controls_page.h"
#include "platform/window.h"
#include "screen.h"
#include "sounds.h"
#include "ui/repeat.h"
#include "user/directories.h"

using namespace socom;

namespace {

const char *const kUsage =
	"usage: socom_menu IMAGE [MOVIE] [--mode accurate|enhanced] [--controls modern|legacy] [--frames N] [--press STEP:BUTTONS]... [--over STEP:won|lost|left]... [--result FILE] [--picture OUT.ppm] [--boot] [--page controls|quit] [--list] [--new] [--fullscreen] [--no-sound] [--films] [--overrides DIR] [--no-overrides] [--strict-overrides]\n"
	"  MOVIE is the one to start with: lobby_Main, if none is given.\n"
	"  Arrow keys; X or Enter is cross, Z or Backspace circle, A square, S triangle, Q and W the shoulder buttons, Space start, Tab select.\n"
	"  A gamepad is as a PSP's. R starts over, M changes mode, Escape asks whether to quit, but not with --press, --over or --frames. What the menus asked for that is not done yet is told at the end.\n"
	"  F2 shows all of them, for the device in use, and changes them, kept in controls.conf of the data directory but not used with --press or --frames. The mouse: the wheel goes up and down, left is cross, right is circle. --controls are those of missions, which F2 shows and changes there.\n"
	"  --press presses buttons without a hand, as 100:down or 2:l+cross. --over ends the mission that is chosen so, without playing it, and a won one hands back what --result says,\n  a file such as socom_play --result writes. --picture draws the last of N frames without a window.\n"
	"  Start or cross ends a film. --films shows them with --picture and --press too, as many steps as they take.\n"
	"  --no-sound keeps quiet, --page controls shows what F2 does in the picture, and quit what Escape does.\n"
	"  --boot starts as the game does, with its scripts, in place of MOVIE.\n"
	"  The campaign is kept in campaign.save of the data directory, on Linux ~/.local/share/socom-me, but not with --press or --frames. --new begins another one in its place.\n"
	"  Files of the player's are taken in place of the disc's, see docs/design/overrides.md. --overrides looks for them in DIR, --no-overrides plays the disc alone,\n"
	"  and --strict-overrides ends if a set of them is refused.\n"
	"  --list tells which movies are open when that changes.\n";

int fail(const std::string &message) {
	std::fprintf(stderr, "%s\n", message.c_str());
	return 1;
}

struct Options {
	std::string image, movie, picture;
	long frames = -1;
	bool list = false;
	bool boot = false;
	bool fresh = false;
	bool fullscreen = false;
	bool help = false;
	bool question = false;  // in the picture
	bool sound = true;
	bool films = false;  // with --picture and --press, where they are left out otherwise
	platform::Scheme scheme = platform::Scheme::Modern;  // of missions
	overrides::Choice overrides;
	std::map<std::uint32_t, std::uint32_t> presses;
	std::map<std::uint32_t, apps::MenuProgram::Over> overs;  // at which steps the mission that is chosen ends, without being played
	std::optional<std::filesystem::path> result;  // what they hand back when won
	render::Settings settings = render::Settings::enhanced();
};

std::optional<Options> parse(int argc, char **argv) {
	Options out;
	for (int i = 1; i < argc; ++i) {
		const std::string arg = argv[i];
		const bool more = i + 1 < argc;
		if (arg == "--mode" && more) {
			const std::string mode = argv[++i];
			if (mode != "accurate" && mode != "enhanced") {
				return std::nullopt;
			}
			out.settings = mode == "accurate" ? render::Settings::accurate() : render::Settings::enhanced();
		} else if (arg == "--controls" && more) {
			const std::string which = argv[++i];
			if (which != "modern" && which != "legacy") {
				return std::nullopt;
			}
			out.scheme = which == "modern" ? platform::Scheme::Modern : platform::Scheme::Legacy;
		} else if (arg == "--frames" && more) {
			out.frames = std::strtol(argv[++i], nullptr, 10);
		} else if (arg == "--picture" && more) {
			out.picture = argv[++i];
		} else if (arg == "--press" && more) {
			const auto press = apps::parsePress(argv[++i]);
			if (!press) {
				return std::nullopt;
			}
			out.presses[press->first] |= press->second;
		} else if (arg == "--over" && more) {
			const std::string text = argv[++i];
			const std::size_t colon = text.find(':');
			const std::string how = colon == std::string::npos ? "" : text.substr(colon + 1);
			using Over = apps::MenuProgram::Over;
			std::uint32_t step = 0;
			const auto [end, error] = std::from_chars(text.data(), text.data() + std::min(colon, text.size()), step);
			if ((how != "won" && how != "lost" && how != "left") || error != std::errc{} || end != text.data() + colon) {
				return std::nullopt;
			}
			out.overs[step] = how == "won" ? Over::Won : how == "lost" ? Over::Lost : Over::Left;
		} else if (arg == "--result" && more) {
			out.result = argv[++i];
		} else if (arg == "--boot") {
			out.boot = true;
		} else if (arg == "--new") {
			out.fresh = true;
		} else if (arg == "--fullscreen") {
			out.fullscreen = true;
		} else if (arg == "--page" && more && (std::strcmp(argv[i + 1], "controls") == 0 || std::strcmp(argv[i + 1], "quit") == 0)) {
			(std::strcmp(argv[++i], "controls") == 0 ? out.help : out.question) = true;
		} else if (arg == "--no-sound") {
			out.sound = false;
		} else if (arg == "--films") {
			out.films = true;
		} else if (arg == "--list") {
			out.list = true;
		} else if (overrides::take(out.overrides, argc, argv, i)) {
			continue;
		} else if (out.image.empty() && !arg.starts_with("--")) {
			out.image = arg;
		} else if (out.movie.empty() && !arg.starts_with("--")) {
			out.movie = arg;
		} else {
			return std::nullopt;
		}
	}
	if (out.movie.empty()) {
		out.movie = "lobby_Main";
	}
	return out.image.empty() || (!out.picture.empty() && out.frames < 1) ? std::nullopt : std::optional(std::move(out));
}

// The menus as they go, a step at a time.
struct Menus {
	Menus(const assets::Screens &screens, const formats::Texts &texts, apps::Worlds with, const Options &chosen)
		: session(screens.library, &texts), options(chosen), worlds(with), program(with) {}

	const ui::Session session;
	const Options &options;
	ui::SessionState state;
	const apps::Worlds worlds;
	apps::MenuProgram program;
	std::uint32_t step = 0;
	std::vector<std::uint32_t> told;
	std::uint32_t empty = 0;
	bool begun = false;
	std::filesystem::path file;  // of the campaign, if it is kept
	std::string disc;
	apps::Campaign written;
	bool asks = false;            // before deleting: not where presses are made up
	std::optional<std::string> deleting;  // the name of the saved profile, while it is asked whether to delete it
	static constexpr std::uint32_t kLongestEmpty = 180;

	bool start() {
		state = {};
		if (options.boot) {
			program.enter(worlds.menus, state);
			return true;
		}
		if (!std::exchange(begun, true)) {
			// As for a new profile.
			program.call("zanim_Play", "ResetCampaignData");
			(void)program.takeKept();
		}
		program.startMusic();
		return session.open(state, options.movie);
	}

	// Goes on with the campaign of a file, and keeps it there from now on.
	// An old one that something else will take the place of stays beside it.
	bool spare(const std::filesystem::path &of, bool whatever) {
		const auto done = apps::setAside(of, whatever);
		if (!done) {
			std::fprintf(stderr, "the old campaign cannot be put aside: %s. What is played now is not kept\n", done.error().c_str());
		}
		return done.has_value();
	}

	void keep(const std::filesystem::path &in, const std::filesystem::path &older, const std::string &of) {
		auto before = options.fresh ? std::optional<apps::Campaign>{} : apps::readCampaign(in, older, of);
		if (!before) {
			std::fprintf(stderr, "the campaign of %s: %s. What is played now is not kept\n", in.string().c_str(), before.error().c_str());
			return;
		}
		if (!spare(in, options.fresh)) {
			return;
		}
		file = in;
		disc = of;
		if (*before) {
			// The scripts of a new one run first.
			ui::SessionState nothing;
			for (int i = 0; i < 120 && !options.boot; ++i) {
				program.step(session, nothing);
			}
			program.resume(**before);
		}
		if (std::error_code error; std::filesystem::exists(in, error)) {
			written = program.campaign();
		}
	}

	void store() {
		if (file.empty()) {
			return;
		}
		if (apps::Campaign now = program.campaign(); now != written) {
			if (const auto done = apps::writeCampaign(file, now, disc); !done) {
				std::fprintf(stderr, "the campaign is not kept: %s\n", done.error().c_str());
			}
			written = std::move(now);
		}
	}

	// Saving goes beside what is kept by itself, and loading back to that. Deleting leaves what is played now.
	void keepAsked() {
		for (const auto what : program.takeKept()) {
			using Keep = apps::MenuProgram::Keep;
			if (options.list) {
				std::printf("step %u: %s\n", step, what == Keep::Save ? "save" : what == Keep::Load ? "load" : what == Keep::Delete ? "delete" : "set aside");
			}
			if (file.empty()) {
				continue;
			}
			std::expected<void, std::string> done;
			if (what == Keep::Save) {
				done = apps::writeSaved(file, program.campaign(), disc);
			} else if (what == Keep::SetAside) {
				done = apps::writeCampaign(file, program.campaign(), disc);
				if (done) {
					done = apps::setAside(file, true);
				}
			} else if (what == Keep::Delete && asks) {
				// The PSP's dialog lists what is saved and asks; with nothing saved there is nothing to ask.
				if (const auto saved = apps::readSaved(file, disc)) {
					deleting = saved->name;
				}
			} else if (what == Keep::Delete) {
				done = apps::deleteSaved(file);
			} else if (const auto before = apps::backToSaved(file, program.campaign(), disc)) {
				program.resume(*before);
			} else {
				done = std::unexpected(before.error());
			}
			if (!done) {
				std::fprintf(stderr, "%s: %s\n", file.string().c_str(), done.error().c_str());
			}
			store();
		}
	}

	// The answer to what was asked before deleting.
	void deleteIf(bool yes) {
		if (yes && !file.empty()) {
			if (const auto done = apps::deleteSaved(file); !done) {
				std::fprintf(stderr, "%s: %s\n", file.string().c_str(), done.error().c_str());
			}
		}
		deleting.reset();
	}

	void finish(apps::MenuProgram::Over how, const std::optional<apps::MissionResult> &back = std::nullopt) {
		empty = 0;
		program.finish(how, state, back);
	}

	std::expected<std::vector<ui::Draw>, ui::Error> advance(std::uint32_t pressed) {
		// Between worlds there is none for some steps, and none while a film is shown.
		empty = state.open.empty() && !program.film() ? empty + 1 : 0;
		if (empty > kLongestEmpty) {
			std::printf("step %u: no menu is open, as what follows is not done yet; back to the start\n", step);
			empty = 0;
			start();
		}
		const auto scripted = options.presses.find(step);
		auto draws = session.step(state, pressed | (scripted == options.presses.end() ? 0 : scripted->second), program);
		// Before the scripts that movies started.
		keepAsked();
		program.step(session, state);
		keepAsked();
		if (const auto over = options.overs.find(step); over != options.overs.end()) {
			const auto back = options.result ? apps::readResult(*options.result) : std::nullopt;
			if (options.result && !back) {
				std::fprintf(stderr, "not a mission's result: %s\n", options.result->string().c_str());
			}
			finish(over->second, back);
		}
		std::vector<std::uint32_t> open;
		for (const ui::OpenMovie &one : state.open) {
			open.push_back(one.hash);
		}
		if (options.list && open != told) {
			std::printf("step %u:", step);
			for (const std::uint32_t hash : open) {
				std::printf(" %08X", hash);
			}
			std::printf("\n");
			told = std::move(open);
		}
		// So that little is lost if this ends otherwise than it should.
		constexpr std::uint32_t kOften = 300;
		if (++step % kOften == 0) {
			store();
		}
		return draws;
	}

	void tell() const {
		if (!program.undone().empty()) {
			std::printf("asked for and not done yet:\n");
		}
		for (const auto &[what, times] : program.undone()) {
			std::printf("  %s (%u)\n", what.c_str(), times);
		}
		if (program.scripts().problems > 0) {
			std::printf("scripts: %u commands that cannot be run\n", program.scripts().problems);
		}
		for (const ui::OpenMovie &one : state.open) {
			if (one.state.problems > 0) {
				std::printf("movie %08X: its code did what cannot be done, %u times\n", one.hash, one.state.problems);
			}
		}
	}
};

// The film that menus have asked for, if they have. Without what is needed it is over at once, and is told.
struct Cinema {
	vfs::Tree &tree;
	std::optional<film::Player> player{};
	bool fresh = false;  // its picture is not on the screen yet

	[[nodiscard]] std::expected<film::Player, std::string> open(const std::string &path) const {
		constexpr std::uint64_t kMost = 256 << 20;
		const vfs::Entry *file = tree.find("PSP_GAME/USRDIR/" + path);
		if (file == nullptr || file->size > kMost) {
			return std::unexpected("no film " + path);
		}
		std::vector<std::byte> bytes(static_cast<std::size_t>(file->size));
		if (const auto read = tree.read(*file, 0, bytes); !read) {
			return std::unexpected(read.error().message);
		}
		auto parsed = formats::parseFilm(bytes);
		if (!parsed) {
			return std::unexpected(path + ": " + parsed.error().message);
		}
		auto made = film::Player::create(std::make_shared<const formats::Film>(std::move(*parsed)));
		return made ? std::expected<film::Player, std::string>(std::move(*made)) : std::unexpected(path + ": " + made.error().message);
	}

	// A step of 1/60 s. skips: the player has seen enough.
	void step(apps::MenuProgram &program, apps::Sounds *sounds, bool skips) {
		if (!program.film()) {
			end(sounds);
			return;
		}
		if (!player) {
			auto opened = open(*program.film());
			if (!opened) {
				std::fprintf(stderr, "%s\n", opened.error().c_str());
				program.endFilm();
				return;
			}
			player.emplace(std::move(*opened));
			if (sounds != nullptr) {
				sounds->film(player->shared());
			}
		}
		fresh |= player->step(1 / 60.0);
		if (skips || player->done()) {
			program.endFilm();
			end(sounds);
		}
	}

	void end(apps::Sounds *sounds) {
		if (player && sounds != nullptr) {
			sounds->endFilm();
		}
		player.reset();
		fresh = false;
	}

	void show(render::Renderer &renderer, apps::Screen &screen) {
		if (!player) {
			screen.endFilm();
		} else if (std::exchange(fresh, false)) {
			const film::Picture &picture = player->picture();
			if (const auto done = screen.film(renderer, {{picture.width, picture.height}, picture.rgba}); !done) {
				std::fprintf(stderr, "a picture of a film: %s\n", done.error().message.c_str());
			}
		}
	}
};

// Pictures of missions on a screen, from the disc.
struct Pictures {
	vfs::Tree &tree;
	cache::Store &store;
	assets::Library *library = nullptr;
	const assets::Armory *armory = nullptr;
	apps::MenuProgram::Pictures shown{};
	apps::ArmoryModels models_{};
	apps::TeamSoldier soldier_{};

	// Before the renderer goes.
	void forget() {
		shown = {};
		models_.forget();
		soldier_.forget();
	}

	// What is drawn over the movies: the items' models, while the armory is there. docs/re/ui-missions.md
	apps::Screen::Models models(const apps::MenuProgram &program, const ui::SessionState &state, render::Renderer &renderer) {
		constexpr std::uint32_t kArmory = 0x55376E21;
		const auto of = program.shown();
		const auto open = [&](std::uint32_t hash) { return std::ranges::any_of(state.open, [&](const ui::OpenMovie &one) { return one.hash == hash && !one.hidden && !one.closing; }); };
		const bool there = open(kArmory);
		// The team screen draws the soldier as the armory draws items, once its movie says it is ready, and so does the screen for choosing a teammate:
		// whom they asked for last. docs/re/ui-missions.md
		constexpr std::uint32_t kTeam = 0xE43267D2, kChoose = 0x78CEB8F4;
		const auto team = std::ranges::find_if(state.open, [&](const ui::OpenMovie &one) { return one.hash == kTeam && !one.hidden && !one.closing; });
		const auto ready = team == state.open.end() ? std::nullopt : std::optional(team->state.variables.find("local_isRenderReady"));
		const bool soldier = (ready && *ready != team->state.variables.end() && ui::toNumber((*ready)->second) == 1) || open(kChoose);
		const auto who = program.soldier();
		if (!there && soldier && library != nullptr && who) {
			if (const auto mission = program.chosenMission()) {
				if (const auto directory = assets::findMission(tree, *mission)) {
					const std::string level = *directory + "SP.ZDB";
					// Dressed as the armory shows them.
					const std::uint32_t one = *who;
					const assets::Loadout *has = program.loadout(one);
					const std::span<const std::uint32_t> items = has == nullptr ? std::span<const std::uint32_t>{} : std::span<const std::uint32_t>(has->items);
					if (!soldier_.of(level, one, items)) {
						soldier_.load(*library, level, one, items, renderer);
					}
					return soldier_.draw(ui::toNumber(program.get("game_time").value_or(ui::Value{0.0})));
				}
			}
			return {};
		}
		if (!there || !of || library == nullptr || armory == nullptr) {
			return {};
		}
		const auto directory = assets::findMission(tree, of->mission);
		if (!directory) {
			return {};
		}
		const std::string level = *directory + "SP.ZDB";
		if (!models_.of(level, of->loadout)) {
			models_.load(*library, level, *armory, of->loadout, renderer);
		}
		const double now = ui::toNumber(program.get("game_time").value_or(ui::Value{0.0}));
		return of->help ? models_.drawHelp(*of->help, now) : models_.draw(of->changing ? std::nullopt : of->chosen, now);
	}

	void show(const apps::MenuProgram &program, render::Renderer &renderer, apps::Screen &screen) {
		if (program.pictures() == shown) {
			return;
		}
		shown = program.pictures();
		screen.clear();
		if (shown.shown.empty()) {
			return;
		}
		const auto directory = assets::findMission(tree, shown.mission);
		for (const auto &[texture, hash] : shown.shown) {
			const auto picture = directory ? assets::loadPicture(tree, store, *directory, hash) : std::unexpected(directory.error());
			if (!picture) {
				std::fprintf(stderr, "a picture of the mission: %s\n", picture.error().message.c_str());
			} else if (!screen.show(renderer, texture, *picture)) {
				std::fprintf(stderr, "a picture of the mission cannot be shown\n");
			}
		}
	}
};

// Has the pictures forget what a renderer made for them, when it goes out of scope before that renderer.
struct Forgetting {
	Pictures &pictures;
	explicit Forgetting(Pictures &of) : pictures(of) {}
	Forgetting(const Forgetting &) = delete;
	Forgetting &operator=(const Forgetting &) = delete;
	~Forgetting() { pictures.forget(); }
};

apps::Sounds::Volumes volumes(const Menus &menus) {
	const auto volume = [&](std::string_view name) {
		const auto value = menus.program.get(name);
		return value ? static_cast<float>(std::clamp(ui::toNumber(*value), 0.0, 100.0) / 100) : 1.0F;
	};
	return {volume("uivar_SOUND_VOLUME"), volume("uivar_MUSIC_VOLUME"), volume("uivar_DIALOG_VOLUME")};
}

// Plays what the menus have asked for, as loud as their options say.
void hear(Menus &menus, apps::Sounds &sounds) {
	sounds.setVolumes(volumes(menus));
	for (const auto &[what, name] : menus.program.takeSounds()) {
		switch (what) {
		case apps::MenuProgram::Heard::What::Play: sounds.play(name); break;
		case apps::MenuProgram::Heard::What::FadeAll: sounds.fade(); break;
		case apps::MenuProgram::Heard::What::StopAll: sounds.stop(); break;
		}
	}
	sounds.step();
}

// What Escape asks. Not where presses are made up, which nobody would answer.
apps::Leaving leavingOf(const Menus &menus) {
	const Options &options = menus.options;
	return {options.presses.empty() && options.overs.empty() && options.frames < 0, {"Quit the game?", menus.file.empty() ? "What you played is not kept." : "The campaign is kept."}};
}

int drawOne(Menus &menus, const assets::Screens &screens, const Options &options, Pictures pictures) {
	std::vector<ui::Draw> draws;
	Cinema cinema{pictures.tree};
	if (options.films) {
		menus.program.showFilms();
	}
	std::string shown;
	for (long i = 0; i < options.frames; ++i) {
		const auto scripted = options.presses.find(menus.step);
		const bool skips = cinema.player && scripted != options.presses.end() && (scripted->second & (ui::kStart | ui::kCross)) != 0;
		cinema.step(menus.program, nullptr, skips);
		if (const std::string now = menus.program.film().value_or(""); now != shown) {
			shown = now;
			if (options.list) {
				std::printf("step %u: film %s\n", menus.step, shown.empty() ? "over" : shown.c_str());
			}
		}
		auto drawn = menus.advance(0);
		if (!drawn) {
			return fail(drawn.error().message);
		}
		draws = std::move(*drawn);
		if (const auto started = menus.program.takeStarted()) {
			std::printf("step %u: started mission %08X\n", menus.step, *started);
		}
		for (const auto &[what, name] : menus.program.takeSounds()) {
			if (options.list) {
				std::printf("step %u: sound %08X%s\n", menus.step, name, what == apps::MenuProgram::Heard::What::Play ? "" : " (the end of all)");
			}
		}
	}
	const auto device = render::Device::create({});
	if (!device) {
		return fail(device.error().message);
	}
	auto renderer = render::Renderer::create(**device, options.settings);
	// What the renderer made goes before it.
	const Forgetting forgetting{pictures};
	auto screen = renderer ? apps::Screen::make(*renderer, screens) : std::unexpected(renderer.error());
	if (screen) {
		pictures.show(menus.program, *renderer, *screen);
		cinema.show(*renderer, *screen);
	}
	platform::Layout usual(platform::Scheme::Menus);
	apps::Leaving question(options.question, {"Quit the game?", "The campaign is kept."});
	if (options.question) {
		(void)question.press(false);
	}
	const auto cover = apps::layOut(options.help ? platform::ControlsPage(usual).lines(platform::Device::Keyboard) : question.lines());
	const auto models = screen ? pictures.models(menus.program, menus.state, *renderer) : apps::Screen::Models{};
	const auto picture = screen ? renderer->render(screen->scene(draws, cover.vertices, cover.indices, models)) : std::unexpected(screen.error());
	if (!picture) {
		return fail(picture.error().message);
	}
	std::ofstream out(options.picture, std::ios::binary);
	out << "P6\n" << picture->extent.width << ' ' << picture->extent.height << "\n255\n";
	for (std::size_t i = 0; i < picture->rgba.size(); ++i) {
		if (i % 4 != 3) {
			out.put(static_cast<char>(picture->rgba[i]));
		}
	}
	std::printf("drawn by %s\n", (*device)->name().c_str());
	menus.tell();
	return out.flush() ? 0 : fail(options.picture + ": cannot write");
}

// Plays a mission in the menus' window until it ends: how it did, or nothing if the window was closed.
std::expected<std::optional<apps::MenuProgram::Over>, std::string> playMission(const std::string &directory, const render::Settings &settings, const Options &options, const apps::Sounds::Volumes &volumes, const std::filesystem::path &result, const apps::MenuProgram &program, platform::Window &window) {
	apps::MissionOptions mission;
	mission.image = options.image;
	mission.levelText = directory;
	mission.settings = settings;
	mission.scheme = options.scheme;
	mission.volumes = volumes;
	mission.wantSound = options.sound;
	mission.result = result.string();
	mission.frames = options.frames;
	mission.asks = options.presses.empty() && options.overs.empty();
	const auto dynamic = program.dynamic();
	mission.dynamic = dynamic.has_value();
	mission.items = program.items();
	mission.sidekick = program.sidekick();
	mission.strikes = program.strikes();
	mission.drops = program.drops();
	const apps::Campaign campaign = program.campaign();
	mission.equity = campaign.equity;
	mission.influence = campaign.influence;
	mission.influenceWord = program.influenceText();
	mission.bought = campaign.bought;
	mission.seed = dynamic.value_or(1);
	// The mission is of what the menus were of.
	mission.files = options.overrides;
	const int code = apps::runMission(std::move(mission), &window);
	using Over = apps::MenuProgram::Over;
	switch (code) {
	case 0: return Over::Left;
	case apps::kWon: return Over::Won;
	case apps::kLost: return Over::Lost;
	case apps::kClosed: return std::nullopt;
	default: return std::unexpected("the mission ended with " + std::to_string(code));
	}
}

// Until the player quits, which is nothing, or starts a mission.
std::expected<std::optional<std::uint32_t>, std::string> play(Menus &menus, const assets::Screens &screens, render::Settings &settings, Pictures pictures, apps::Sounds &sounds, platform::Window &window) {
	const Options &options = menus.options;
	// Not where presses are made up, so that those runs repeat.
	const auto kept = options.presses.empty() && options.frames < 0 ? user::dataDirectory() : std::nullopt;
	const auto controlsFile = kept ? std::optional(*kept / "controls.conf") : std::nullopt;
	auto controls = platform::Controls::create(controlsFile ? platform::readLayout(*controlsFile, platform::Scheme::Menus) : platform::Layout(platform::Scheme::Menus));
	if (!controls) {
		return std::unexpected(std::string("no gamepads: ") + SDL_GetError());
	}
	std::optional<render::Renderer> renderer;
	// What the renderer made goes before it.
	const Forgetting forgetting{pictures};
	std::optional<apps::Screen> screen;
	const auto remake = [&]() -> std::expected<void, render::Error> {
		screen.reset();
		pictures.forget();
		auto made = render::Renderer::create(window.device(), settings);
		if (!made) {
			return std::unexpected(made.error());
		}
		renderer.emplace(std::move(*made));
		auto drawn = apps::Screen::make(*renderer, screens);
		if (!drawn) {
			return std::unexpected(drawn.error());
		}
		screen.emplace(std::move(*drawn));
		pictures.forget();
		return {};
	};
	if (auto done = remake(); !done) {
		return std::unexpected(done.error().message);
	}
	std::printf("drawn by %s\n", window.device().name().c_str());
	constexpr std::uint64_t kSecond = 1'000'000'000;
	// As with a picture, not where presses are made up.
	if (options.presses.empty() || options.films) {
		menus.program.showFilms();
	}
	Cinema cinema{pictures.tree};
	std::vector<ui::Draw> draws;
	std::uint32_t pressed = 0, past = 0;  // the last is held from the page of controls or the question
	ui::Repeat repeat;
	bool helping = false;
	platform::ControlsPage page(controls->layout());
	apps::Leaving leaving = leavingOf(menus);
	menus.asks = options.presses.empty() && options.overs.empty() && options.frames < 0;
	std::optional<apps::Leaving> deleting;
	const auto closePage = [&] {
		helping = false;
		if (page.takeChanged()) {
			const std::string problem = controlsFile ? platform::writeLayout(*controlsFile, controls->layout()) : "there is no data directory, or presses are made up";
			if (!problem.empty()) {
				std::fprintf(stderr, "the controls are not kept: %s\n", problem.c_str());
			}
		}
	};
	std::uint64_t before = SDL_GetTicksNS(), owed = kSecond / 60;
	while (options.frames < 0 || menus.step < static_cast<std::uint32_t>(options.frames)) {
		bool again = false;
		SDL_Event event;
		while (SDL_PollEvent(&event)) {
			const auto actions = controls->handle(event);
			if (event.type == SDL_EVENT_QUIT) {
				if (helping) {
					closePage();
				}
				return std::nullopt;
			}
			// The menus do not hear what is pressed over them.
			if (helping) {
				if (page.handle(event) == platform::ControlsPage::Result::Closed) {
					closePage();
				}
				continue;
			}
			if (leaving.open()) {
				if (leaving.handle(event, apps::clickedAt(event))) {
					return std::nullopt;
				}
				continue;
			}
			if (deleting && deleting->open()) {
				const bool yes = deleting->handle(event, apps::clickedAt(event));
				if (!deleting->open()) {
					menus.deleteIf(yes);
					deleting.reset();
				}
				continue;
			}
			for (const platform::Action action : actions) {
				switch (action) {
				case platform::Action::Quit:
					if (leaving.press(false) == apps::Leaving::Quit::Leaves) {
						return std::nullopt;
					}
					break;
				case platform::Action::Help:
					helping = true;
					page.show(controls->device());
					break;
				case platform::Action::MenuRestart: menus.start(); break;
				case platform::Action::Picture:
					settings = settings == render::Settings::accurate() ? render::Settings::enhanced() : render::Settings::accurate();
					again = true;
					break;
				default: pressed |= apps::menuButtons({&action, 1}); break;
				}
			}
		}
		const std::uint32_t down = apps::menuHeld(controls->layout(), controls->held());
		if (menus.deleting && !deleting) {
			deleting.emplace(true, apps::deletingSaved(*menus.deleting));
			(void)deleting->press(false);
		}
		const bool covered = helping || leaving.open() || deleting.has_value();
		past = covered ? down : past & down;
		if (again) {
			if (auto done = remake(); !done) {
				return std::unexpected(done.error().message);
			}
		}
		const std::uint64_t now = SDL_GetTicksNS();
		// After a long pause, as of a window that is moved, it does not catch up.
		owed += std::min(now - before, kSecond / 10);
		before = now;
		for (; owed >= kSecond / 60; owed -= kSecond / 60) {
			const std::uint32_t buttons = std::exchange(pressed, 0) | repeat.step(covered ? 0 : down & ~past);
			const bool filming = cinema.player.has_value();
			cinema.step(menus.program, &sounds, filming && (buttons & (ui::kStart | ui::kCross)) != 0);
			auto drawn = menus.advance(filming ? 0 : buttons);
			if (!drawn) {
				return std::unexpected(drawn.error().message);
			}
			draws = std::move(*drawn);
			if (const auto started = menus.program.takeStarted()) {
				return started;
			}
		}
		hear(menus, sounds);
		pictures.show(menus.program, *renderer, *screen);
		cinema.show(*renderer, *screen);
		const auto cover = apps::layOut(helping ? page.lines() : leaving.open() || !deleting ? leaving.lines() : deleting->lines());
		if (auto done = window.present(*renderer, screen->scene(draws, cover.vertices, cover.indices, pictures.models(menus.program, menus.state, *renderer))); !done) {
			return std::unexpected(done.error().message);
		}
		std::fflush(stdout);
	}
	return std::nullopt;
}

}  // namespace

int main(int argc, char **argv) {
	const auto options = parse(argc, argv);
	if (!options) {
		return fail(kUsage);
	}
	auto opened = overrides::open(options->image, options->overrides);
	if (!opened) {
		return fail(opened.error().message);
	}
	for (const std::string &line : overrides::describe(*opened)) {
		std::fprintf(stderr, "%s\n", line.c_str());
	}
	const auto directory = cache::userCacheDirectory();
	auto store = directory ? cache::Store::open(*directory) : std::unexpected(std::string("no cache directory: set XDG_CACHE_HOME or HOME"));
	if (!store) {
		return fail(store.error());
	}
	// What models of the disc are drawn from.
	auto read = game::libraryOver(std::move(opened->tree), opened->disc, *store);
	if (!read) {
		return fail(read.error().message);
	}
	const auto library = std::move(*read);
	vfs::Tree &tree = library->tree();
	const auto screens = assets::loadScreens(tree, *store, "PSP_GAME/USRDIR/RUN/UI_FLASH/FLASH_SP.ZDB");
	const auto texts = assets::loadTexts(tree);
	if (!screens || !texts) {
		return fail((!screens ? screens.error() : texts.error()).message);
	}
	const auto scripts = assets::loadProgram(tree, "PSP_GAME/USRDIR/RUN/UI_FLASH/UI_FLASH.ZDB");
	const auto films = assets::loadProgram(tree, "PSP_GAME/USRDIR/RUN/UI_MOVIE/UI_MOVIE.ZDB");
	const auto missions = assets::loadMissions(tree);
	const auto teams = assets::loadTeams(tree);
	const auto armory = assets::loadArmory(tree);
	const auto variables = assets::loadVariables(tree);
	const auto offers = assets::loadOffers(tree);
	if (!variables || !offers) {
		return fail((!variables ? variables.error() : offers.error()).message);
	}
	if (!scripts || !films || !missions || !teams || !armory) {
		return fail((!scripts ? scripts.error() : !films ? films.error() : !missions ? missions.error() : !teams ? teams.error() : armory.error()).message);
	}
	Menus menus(*screens, *texts, {&*scripts, &*films, &*missions, &*texts, &*teams, &*variables, &*armory, &*offers}, *options);
	if (!menus.start()) {
		return fail("no movie " + options->movie);
	}
	if (!options->picture.empty()) {
		return drawOne(menus, *screens, *options, {tree, *store, &*library, &*armory});
	}
	// Not where presses are made up, so that those runs repeat.
	if (options->presses.empty() && options->overs.empty() && options->frames < 0) {
		const auto data = user::dataDirectory();
		if (data) {
			// Once it was in the cache, which may be cleared.
			menus.keep(*data / "campaign.save", *directory / "campaign.save", opened->disc);
		} else {
			std::fprintf(stderr, "no directory for the campaign: set XDG_DATA_HOME or HOME, or on Windows LOCALAPPDATA. What is played now is not kept\n");
		}
	}
	render::Settings settings = options->settings;
	apps::Sounds sounds(tree, options->sound, {"UI", "ECHO"});
	auto window = platform::Window::create("socom-me", {1440, 816}, options->fullscreen);
	if (!window) {
		return fail(window.error().message);
	}
	for (;;) {
		const auto started = play(menus, *screens, settings, {tree, *store, &*library, &*armory}, sounds, **window);
		sounds.leave();
		if (!started) {
			return fail(started.error());
		}
		menus.store();
		if (!*started) {
			menus.tell();
			sounds.tell();
			return 0;
		}
		auto place = assets::findMission(tree, **started);
		if (place && menus.program.dynamic() && tree.find(*place + "DYNAMIC.ZDB") == nullptr) {
			// One has its own beside the story's. Another has none, which is told by who looks for it.
			constexpr std::string_view kStory = "_SP/";
			const std::string beside = place->ends_with(kStory) ? place->substr(0, place->size() - kStory.size()) + "_DYN/" : *place;
			place = tree.find(beside + "DYNAMIC.ZDB") != nullptr ? beside : *place;
		}
		// What it hands back, which is of this mission only.
		const auto result = *directory / "mission.result";
		std::error_code ignored;
		std::filesystem::remove(result, ignored);
		using Over = apps::MenuProgram::Over;
		const auto over = place ? playMission(*place, settings, *options, volumes(menus), result, menus.program, **window) : std::unexpected(place.error().message);
		if (!over) {
			std::fprintf(stderr, "%s\n", over.error().c_str());
		}
		const auto back = apps::readResult(result);
		menus.finish(over ? over->value_or(Over::Left) : Over::Left, back);
		menus.store();
		if (over && !*over) {
			menus.tell();
			sounds.tell();
			return 0;
		}
	}
}
