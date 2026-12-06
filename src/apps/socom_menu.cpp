// Plays the front end of the game on a disc: its menus, and the missions they start (frontend.h).
#include <algorithm>
#include <charconv>
#include <cstdio>
#include <cstring>

#include "frontend.h"
#include "menu_input.h"
#include "game/profile.h"
#include "overrides/open.h"

using namespace socom;

namespace {

const char *const kUsage =
	"usage: socom_menu IMAGE [MOVIE] [--mode accurate|enhanced] [--controls modern|legacy] [--frames N] [--press STEP:BUTTONS]... [--over STEP:won|lost|left]... [--result FILE] [--profile FILE] [--picture OUT.ppm] [--boot] [--page controls|quit] [--list] [--new] [--fullscreen] [--no-sound] [--films] [--overrides DIR] [--no-overrides] [--strict-overrides]\n"
	"  MOVIE is the one to start with, of Fireteam Bravo 2 lobby_Main if none is given.\n"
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
	"  --list tells which movies are open when that changes.\n"
	"  Of Fireteam Bravo the title is shown, in a window or as a picture; cross on it leads to the profile page, whose keyboard takes a name, and Enter to the main menu. The profile is kept in ftb1-profile of the data directory,\n  but not with --press or --frames; --profile keeps it in FILE, with those too.\n";

int fail(const std::string &message) {
	std::fprintf(stderr, "%s\n", message.c_str());
	return 1;
}

std::optional<apps::MenuOptions> parse(int argc, char **argv) {
	apps::MenuOptions out;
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
		} else if (arg == "--profile" && more) {
			out.profile = argv[++i];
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
	return out.image.empty() || (!out.picture.empty() && out.frames < 1) ? std::nullopt : std::optional(std::move(out));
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
	// A game that does not play yet shows as much of its front end as there is.
	const auto title = game::known(opened->disc);
	if (!title) {
		return fail(title.error().message);
	}
	return apps::frontendFor(*game::profileFor(*title))->run(*options, std::move(*opened));
}
