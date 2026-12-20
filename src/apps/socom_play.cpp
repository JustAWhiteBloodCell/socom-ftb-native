// Walks about in a level. Fireteam Bravo 2 only.
#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string_view>

#include "mission_run.h"

using namespace socom;

namespace {

int fail(const std::string &message) {
	std::fprintf(stderr, "%s\n", message.c_str());
	return 1;
}

const char *const kUsage =
	"usage: socom_play IMAGE LEVEL [--at X Y Z DEGREES] [--mate-at X Y Z] [--character FILE MESH] [--people SEED|none] [--dynamic] [--items HASH,...] [--fuzz SEED[-LAST] [STEPS]] [--fuzz-place [SEED]] [--fuzz-out PREFIX] [--replay FILE] [--sidekick 0|1|2] [--mode accurate|enhanced] [--controls modern|legacy] [--assist off|light|game] [--overlay] [--no-hud] [--no-sound] [--volume-effects|--volume-music|--volume-speech PERCENT]... [--result FILE] [--page map|pause|team|controls|quit] [--frames N] [--bench N] [--phases] [--order NAME]... [--do STEPS,X,Y,BUTTONS[,RIGHT,UP]]... [--picture OUT.ppm] [--overrides DIR] [--no-overrides] [--strict-overrides]\n"
	"  LEVEL is any part of the path of a file with a level, FILE of one with characters. Without --character it is the mission's player,\n"
	"  and without --at they stand where the mission starts, or somewhere if that is not known.\n"
	"  Who else is there is chosen by SEED, a number; 1 without --people. --dynamic plays a mission that is made up by it.\n"
	"  --items: what the player takes, as hashes of names: two weapons, three pieces of equipment, two attachments of the first weapon and one of the second. Without it what the mission gives.\n"
	"  --sidekick: the teammate, as the team screen chooses: 0 Lonestar, 1 Wraith (as without it), 2 Bronco.\n"
	"  --fuzz plays the random natural input of each seed from SEED to LAST for STEPS (3600) with --picture, each from the mission's start, and says what goes wrong;\n"
	"  --fuzz-place starts each at a walkable place its seed (or SEED) chooses; --fuzz-out keeps the input of a seed that found something as PREFIX SEED .input, --replay plays it again.\n"
	"  --controls: modern, as it is without, goes with W A S D or the left stick and looks with the mouse or the right one. legacy is as on a PSP.\n"
	"  --assist: how much target lock helps in a run with --do: game, as it is without, as the game does; light turns half as far and three times as slowly; off never. A played mission has the controls' own.\n"
	"  F2, or the right stick pressed, shows all keys and buttons of the scheme and the device in use, where they and the speeds of looking can be changed. Escape closes a page, and else asks whether to quit, but not with --frames or --do.\n"
	"  What is changed is kept in controls.conf of the data directory, on Linux ~/.local/share/socom-me.\n"
	"  A tap of the button to act restrains, plants a charge or picks up what is in front of the player; held, it reloads. The one for the mode, held, opens the wheel.\n"
	"  --overlay starts with the details on, --no-hud is without the HUD, --no-sound keeps quiet, --page map|pause|team|controls|quit shows one in the picture.\n"
	"  Files of the player's are taken in place of the disc's, see docs/design/overrides.md. --overrides looks for them in DIR, --no-overrides plays the disc alone,\n"
	"  and --strict-overrides ends if a set of them is refused.\n"
	"  --order gives the teammate an order before the --do that follows it, as the team menu does: fire, hold-fire, follow, hold, move, cover or plant;\n"
	"  the last three are about what the crosshair is on, plant also at a place of use, such as one the teammate is to disable.\n"
	"  --bench draws N pictures without a window, a step and a turn of 2 degrees each after what --do says, and prints how long their parts take, in ms.\n"
	"  --phases prints that of a window's pictures at the end.\n"
	"  --result writes what a won mission hands back to the menus.\n"
	"  It ends with 10 when the mission is won, and with 11 when it is lost.\n"
	"  --picture draws one picture without a window, after what --do says: so many steps of 1/60 s with the stick at X and Y, -1 to 1,\n"
	"  up and right being positive, and buttons of L (aside), R (lock), T (stance), D (look around), X (fire), S (reload), O (circle), I and U (zoom in and out) and F (mode of firing, or longer, the wheel), or - for none.\n"
	"  With RIGHT and UP, degrees in each step, it looks by them and the stick is as in the modern scheme. It prints where the player is and how many others there are.\n";

constexpr std::array<std::pair<std::string_view, sim::Order>, 7> kOrders{{{"fire", sim::Order::FireAtWill}, {"hold-fire", sim::Order::HoldFire}, {"follow", sim::Order::Follow},
	{"hold", sim::Order::HoldPosition}, {"move", sim::Order::MoveTo}, {"cover", sim::Order::Cover}, {"plant", sim::Order::Plant}}};

// A part of what --do says.
std::optional<std::pair<int, sim::Input>> parseStep(const char *text) {
	int count = 0;
	float x = 0, y = 0, right = 0, up = 0;
	std::array<char, 12> buttons{};
	const int found = std::sscanf(text, "%d,%f,%f,%11[LRTDXSFOIU-],%f,%f", &count, &x, &y, buttons.data(), &right, &up);
	if ((found != 4 && found != 6) || !(std::abs(right) <= 300) || !(std::abs(up) <= 300) || count < 0 || !(std::abs(x) <= 1) || !(std::abs(y) <= 1)) {
		return std::nullopt;
	}
	const auto byte = [](float value) { return static_cast<std::uint8_t>(std::clamp(128 + std::lround(value * 127.5f), 0l, 255l)); };
	const auto has = [&](char button) { return std::string_view(buttons.data()).contains(button); };
	return std::pair{count, sim::Input{byte(x), byte(-y), has('L'), has('R'), has('T'), has('D'), has('X'), has('S'), has('F'), has('O'),
									   found == 6, static_cast<std::int16_t>(std::lround(right * 100)), static_cast<std::int16_t>(std::lround(up * 100)), has('I'), has('U')}};
}

}  // namespace

int main(int argc, char **argv) {
	apps::MissionOptions out;
	for (int i = 1; i < argc; ++i) {
		const std::string arg = argv[i];
		if (arg == "--at" && i + 4 < argc) {
			out.at.emplace();
			for (float &value : *out.at) {
				value = std::strtof(argv[++i], nullptr);
			}
		} else if (arg == "--mate-at" && i + 3 < argc) {
			out.mateAt.emplace();
			for (float &value : *out.mateAt) {
				value = std::strtof(argv[++i], nullptr);
			}
		} else if (arg == "--character" && i + 2 < argc) {
			out.personText = argv[++i];
			out.personMesh = std::max(std::strtoul(argv[++i], nullptr, 10), 1ul) - 1;
		} else if (arg == "--people" && i + 1 < argc) {
			const std::string text = argv[++i];
			out.seed = text == "none" ? std::nullopt : std::optional<std::uint64_t>(std::strtoull(text.c_str(), nullptr, 10));
		} else if (arg == "--page" && i + 1 < argc) {
			const std::string which = argv[++i];
			if (which != "map" && which != "pause" && which != "team" && which != "controls" && which != "quit") {
				return fail(kUsage);
			}
			out.showControls = which == "controls";
			out.showQuestion = which == "quit";
			out.page = out.showControls || out.showQuestion ? hud::Page::Playing : which == "map" ? hud::Page::Map : which == "pause" ? hud::Page::Pause : hud::Page::Team;
		} else if (arg == "--assist" && i + 1 < argc) {
			const std::string which = argv[++i];
			if (which != "off" && which != "light" && which != "game") {
				return fail(kUsage);
			}
			out.assist = which == "off" ? sim::Assist::Off : which == "light" ? sim::Assist::Light : sim::Assist::Game;
		} else if (arg == "--controls" && i + 1 < argc) {
			const std::string which = argv[++i];
			if (which != "modern" && which != "legacy") {
				return fail(kUsage);
			}
			out.scheme = which == "modern" ? platform::Scheme::Modern : platform::Scheme::Legacy;
		} else if (arg == "--items" && i + 1 < argc) {
			const std::string text = argv[++i];
			for (std::size_t at = 0; at < text.size();) {
				std::uint32_t name = 0;
				const auto [end, error] = std::from_chars(text.data() + at, text.data() + text.size(), name, 16);
				at = static_cast<std::size_t>(end - text.data()) + 1;
				if (error != std::errc{} || (end != text.data() + text.size() && *end != ',')) {
					return fail(arg + " " + text + ": not hashes of names");
				}
				out.items.push_back(name);
			}
			if (out.items.size() != 8) {
				return fail(arg + " " + text + ": not 8 of them");
			}
		} else if (arg == "--sidekick" && i + 1 < argc) {
			const std::string_view which = argv[++i];
			if (which != "0" && which != "1" && which != "2") {
				return fail("--sidekick " + std::string(which) + ": not 0, 1 or 2\n" + kUsage);
			}
			out.sidekick = static_cast<std::uint32_t>(which[0] - '0');
		} else if (arg == "--fuzz" && i + 1 < argc) {
			char *end = nullptr;
			out.fuzz = std::strtoull(argv[++i], &end, 10);
			out.fuzzLast = *end == '-' ? std::strtoull(end + 1, &end, 10) : *out.fuzz;
			if (*end != 0 || out.fuzzLast < *out.fuzz) {
				return fail("--fuzz " + std::string(argv[i]) + ": not SEED or FIRST-LAST\n" + kUsage);
			}
			if (i + 1 < argc && argv[i + 1][0] != '-') {
				out.fuzzSteps = std::atoi(argv[++i]);
			}
		} else if (arg == "--fuzz-place") {
			out.fuzzPlace = true;
			if (i + 1 < argc && argv[i + 1][0] != '-') {
				out.fuzzPlaceSeed = std::strtoull(argv[++i], nullptr, 10);
			}
		} else if (arg == "--fuzz-out" && i + 1 < argc) {
			out.fuzzOut = argv[++i];
		} else if (arg == "--replay" && i + 1 < argc) {
			out.replay = argv[++i];
		} else if (arg == "--dynamic") {
			out.dynamic = true;
		} else if (arg == "--no-hud") {
			out.showHud = false;
		} else if ((arg == "--volume-effects" || arg == "--volume-music" || arg == "--volume-speech") && i + 1 < argc) {
			const std::string text = argv[++i];
			int percent = -1;
			if (const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), percent); error != std::errc{} || end != text.data() + text.size() || percent < 0 || percent > 100) {
				return fail(arg + " " + text + ": not 0 to 100");
			}
			(arg == "--volume-effects" ? out.volumes.effects : arg == "--volume-music" ? out.volumes.music : out.volumes.speech) = static_cast<float>(percent) / 100;
		} else if (arg == "--result" && i + 1 < argc) {
			out.result = argv[++i];
		} else if (arg == "--no-sound") {
			out.wantSound = false;
		} else if (arg == "--fullscreen") {
			out.fullscreen = true;
		} else if (arg == "--overlay") {
			out.overlay = true;
		} else if (arg == "--frames" && i + 1 < argc) {
			out.frames = std::strtol(argv[++i], nullptr, 10);
		} else if (arg == "--bench" && i + 1 < argc) {
			out.bench = std::strtol(argv[++i], nullptr, 10);
		} else if (arg == "--phases") {
			out.timed = true;
		} else if (arg == "--do" && i + 1 < argc) {
			const auto step = parseStep(argv[++i]);
			if (!step) {
				return fail(std::string("--do ") + argv[i] + ": not STEPS,X,Y,BUTTONS or STEPS,X,Y,BUTTONS,RIGHT,UP\n" + kUsage);
			}
			out.script.push_back(*step);
		} else if (arg == "--order" && i + 1 < argc) {
			const std::string_view name = argv[++i];
			const auto found = std::ranges::find(kOrders, name, &std::pair<std::string_view, sim::Order>::first);
			if (found == kOrders.end()) {
				return fail(std::string("--order ") + argv[i] + ": not fire, hold-fire, follow, hold, move, cover or plant\n" + kUsage);
			}
			out.orders.emplace_back(out.script.size(), found->second);
		} else if (arg == "--picture" && i + 1 < argc) {
			out.picture = argv[++i];
		} else if (arg == "--mode" && i + 1 < argc) {
			out.settings = std::strcmp(argv[++i], "accurate") == 0 ? render::Settings::accurate() : render::Settings::enhanced();
		} else if (overrides::take(out.files, argc, argv, i)) {
			continue;
		} else if (out.image.empty() && !arg.starts_with("--")) {
			out.image = arg;
		} else if (out.levelText.empty() && !arg.starts_with("--")) {
			out.levelText = arg;
		} else {
			return fail(kUsage);
		}
	}
	if (out.levelText.empty()) {
		return fail(kUsage);
	}
	return apps::runMission(std::move(out));
}
