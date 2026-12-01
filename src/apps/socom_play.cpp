// Walks about in a level. Fireteam Bravo 2 only.
#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>

#include "character.h"
#include "chase.h"
#include "campaign.h"
#include "hud_input.h"
#include "hud_view.h"
#include "callouts.h"
#include "mission_sounds.h"
#include "overlay.h"
#include "overrides/open.h"
#include "scenery.h"
#include "sounds.h"
#include "platform/controls.h"
#include "platform/controls_page.h"
#include "platform/window.h"
#include "user/directories.h"
#include "render/phases.h"
#include "formats/names.h"
#include "sim/action.h"
#include "sim/ai.h"
#include "sim/combat.h"
#include "sim/people.h"
#include "sim/rules.h"
#include "sim/save.h"
#include "sim/story.h"

using namespace socom;

namespace {

const std::uint32_t kTeammateName = formats::nameHash("able2");

int fail(const std::string &message) {
	std::fprintf(stderr, "%s\n", message.c_str());
	return 1;
}

const char *const kUsage =
	"usage: socom_play IMAGE LEVEL [--at X Y Z DEGREES] [--character FILE MESH] [--people SEED|none] [--mode accurate|enhanced] [--controls modern|legacy] [--overlay] [--no-hud] [--no-sound] [--volume-effects|--volume-music|--volume-speech PERCENT]... [--result FILE] [--page map|pause|team|controls] [--frames N] [--bench N] [--phases] [--do STEPS,X,Y,BUTTONS[,RIGHT,UP]]... [--picture OUT.ppm] [--overrides DIR] [--no-overrides] [--strict-overrides]\n"
	"  LEVEL is any part of the path of a file with a level, FILE of one with characters. Without --character it is the mission's player,\n"
	"  and without --at they stand where the mission starts, or somewhere if that is not known.\n"
	"  Who else is there is chosen by SEED, a number; 1 without --people.\n"
	"  --controls: modern, as it is without, goes with W A S D or the left stick and looks with the mouse or the right one. legacy is as on a PSP.\n"
	"  F2, or the right stick pressed, shows all keys and buttons of the scheme and the device in use, where they and the speeds of looking can be changed. Escape quits.\n"
	"  What is changed is kept in controls.conf of the data directory, on Linux ~/.local/share/socom-me.\n"
	"  A tap of the button to act restrains, plants a charge or picks up what is in front of the player; held, it reloads. The one for the mode, held, opens the wheel.\n"
	"  --overlay starts with the details on, --no-hud is without the HUD, --no-sound keeps quiet, --page map|pause|team|controls shows one in the picture.\n"
	"  Files of the player's are taken in place of the disc's, see docs/design/overrides.md. --overrides looks for them in DIR, --no-overrides plays the disc alone,\n"
	"  and --strict-overrides ends if a set of them is refused.\n"
	"  --bench draws N pictures without a window, a step and a turn of 2 degrees each after what --do says, and prints how long their parts take, in ms.\n"
	"  --phases prints that of a window's pictures at the end.\n"
	"  --result writes what a won mission hands back to the menus.\n"
	"  It ends with 10 when the mission is won, and with 11 when it is lost.\n"
	"  --picture draws one picture without a window, after what --do says: so many steps of 1/60 s with the stick at X and Y, -1 to 1,\n"
	"  up and right being positive, and buttons of L (aside), R (lock), T (stance), D (look around), X (fire), S (reload), O (circle), I and U (zoom in and out) and F (mode of firing, or longer, the wheel), or - for none.\n"
	"  With RIGHT and UP, degrees in each step, it looks by them and the stick is as in the modern scheme.\n";

std::optional<std::string> findFile(assets::Library &library, const std::string &part, bool level) {
	for (const std::string &file : library.files()) {
		const auto entries = file.contains(part) ? library.entries(file) : std::unexpected(disc::Error{});
		if (entries && !entries->empty() && (entries->front().type == "ISLE") == level) {
			return file;
		}
	}
	return std::nullopt;
}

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

// Other things that are drawn as people are: keys among the types.
constexpr std::uint32_t kArmedOtherwise = 0xFFFFFFFE;
constexpr std::array<std::uint32_t, 2> kGrenades{0xFFFFFFF0, 0xFFFFFFF1};
// How many pixels of the PSP's screen the mouse of an event goes for each of its own.
float mouseScale(const SDL_Event &event) {
	int width = 0, height = 0;
	SDL_Window *window = SDL_GetWindowFromEvent(&event);
	if (window == nullptr || !SDL_GetWindowSize(window, &width, &height)) {
		return 1;
	}
	const std::int32_t drawn = platform::letterbox({static_cast<std::uint32_t>(std::max(width, 0)), static_cast<std::uint32_t>(std::max(height, 0))}).width;
	return drawn > 0 ? static_cast<float>(render::kPspScreen.width) / static_cast<float>(drawn) : 1;
}

}  // namespace

int main(int argc, char **argv) {
	long frames = -1, bench = 0;
	bool timed = false;
	bool overlay = false, showHud = true, wantSound = true, fullscreen = false, showControls = false;
	apps::Sounds::Volumes volumes = apps::Sounds::kUsual;
	auto page = hud::Page::Playing;
	auto scheme = platform::Scheme::Modern;
	std::vector<std::pair<int, sim::Input>> script;
	std::string image, levelText, picture, personText, result;
	std::size_t personMesh = 0;
	std::optional<std::array<float, 4>> at;
	std::optional<std::uint64_t> seed = 1;
	auto settings = render::Settings::enhanced();
	overrides::Choice files;
	for (int i = 1; i < argc; ++i) {
		const std::string arg = argv[i];
		if (arg == "--at" && i + 4 < argc) {
			at.emplace();
			for (float &value : *at) {
				value = std::strtof(argv[++i], nullptr);
			}
		} else if (arg == "--character" && i + 2 < argc) {
			personText = argv[++i];
			personMesh = std::max(std::strtoul(argv[++i], nullptr, 10), 1ul) - 1;
		} else if (arg == "--people" && i + 1 < argc) {
			const std::string text = argv[++i];
			seed = text == "none" ? std::nullopt : std::optional<std::uint64_t>(std::strtoull(text.c_str(), nullptr, 10));
		} else if (arg == "--page" && i + 1 < argc) {
			const std::string which = argv[++i];
			if (which != "map" && which != "pause" && which != "team" && which != "controls") {
				return fail(kUsage);
			}
			showControls = which == "controls";
			page = showControls ? hud::Page::Playing : which == "map" ? hud::Page::Map : which == "pause" ? hud::Page::Pause : hud::Page::Team;
		} else if (arg == "--controls" && i + 1 < argc) {
			const std::string which = argv[++i];
			if (which != "modern" && which != "legacy") {
				return fail(kUsage);
			}
			scheme = which == "modern" ? platform::Scheme::Modern : platform::Scheme::Legacy;
		} else if (arg == "--no-hud") {
			showHud = false;
		} else if ((arg == "--volume-effects" || arg == "--volume-music" || arg == "--volume-speech") && i + 1 < argc) {
			const std::string text = argv[++i];
			int percent = -1;
			if (const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), percent); error != std::errc{} || end != text.data() + text.size() || percent < 0 || percent > 100) {
				return fail(arg + " " + text + ": not 0 to 100");
			}
			(arg == "--volume-effects" ? volumes.effects : arg == "--volume-music" ? volumes.music : volumes.speech) = static_cast<float>(percent) / 100;
		} else if (arg == "--result" && i + 1 < argc) {
			result = argv[++i];
		} else if (arg == "--no-sound") {
			wantSound = false;
		} else if (arg == "--fullscreen") {
			fullscreen = true;
		} else if (arg == "--overlay") {
			overlay = true;
		} else if (arg == "--frames" && i + 1 < argc) {
			frames = std::strtol(argv[++i], nullptr, 10);
		} else if (arg == "--bench" && i + 1 < argc) {
			bench = std::strtol(argv[++i], nullptr, 10);
		} else if (arg == "--phases") {
			timed = true;
		} else if (arg == "--do" && i + 1 < argc) {
			const auto step = parseStep(argv[++i]);
			if (!step) {
				return fail(std::string("--do ") + argv[i] + ": not STEPS,X,Y,BUTTONS or STEPS,X,Y,BUTTONS,RIGHT,UP\n" + kUsage);
			}
			script.push_back(*step);
		} else if (arg == "--picture" && i + 1 < argc) {
			picture = argv[++i];
		} else if (arg == "--mode" && i + 1 < argc) {
			settings = std::strcmp(argv[++i], "accurate") == 0 ? render::Settings::accurate() : render::Settings::enhanced();
		} else if (overrides::take(files, argc, argv, i)) {
			continue;
		} else if (image.empty() && !arg.starts_with("--")) {
			image = arg;
		} else if (levelText.empty() && !arg.starts_with("--")) {
			levelText = arg;
		} else {
			return fail(kUsage);
		}
	}
	if (levelText.empty()) {
		return fail(kUsage);
	}
	const auto directory = cache::userCacheDirectory();
	auto store = directory ? cache::Store::open(*directory) : std::unexpected(std::string("no cache directory: set XDG_CACHE_HOME or HOME"));
	if (!store) {
		return fail(store.error());
	}
	auto opened = overrides::open(image, files);
	if (!opened) {
		return fail(opened.error().message);
	}
	for (const std::string &line : overrides::describe(*opened)) {
		std::fprintf(stderr, "%s\n", line.c_str());
	}
	const auto owned = assets::Library::over(std::move(opened->tree), std::move(*store));
	assets::Library &library = *owned;
	const auto levelFile = findFile(library, levelText, true);
	if (!levelFile) {
		return fail("no level has \"" + levelText + "\" in its path");
	}
	const std::size_t levelIndex = library.entries(*levelFile)->front().index;
	const auto about = library.mission(*levelFile);
	auto scripts = about && seed ? library.scripts(*levelFile) : std::unexpected(assets::Error{});
	if (about && seed && !scripts) {
		return fail(scripts.error().message);
	}
	auto usables = library.usables(*levelFile);
	if (!usables) {
		return fail(usables.error().message);
	}
	const auto apart = scripts ? sim::switchable(about->people, scripts->program, *usables) : std::set<std::uint32_t>{};
	auto level = library.load(*levelFile, levelIndex, std::nullopt, true, apart);
	// The mission's player, or a mesh that is asked for.
	const auto loadPerson = [&]() -> std::expected<assets::Asset, assets::Error> {
		if (personText.empty()) {
			return library.player(*levelFile);
		}
		const auto file = findFile(library, personText, false);
		if (!file) {
			return std::unexpected(assets::Error{assets::ErrorCode::OutOfRange, "no file with models has \"" + personText + "\" in its path"});
		}
		return library.load(*file, library.entries(*file)->front().index, personMesh);
	};
	auto person = loadPerson();
	const auto placing = library.start(*levelFile);
	const auto polygons = library.collision(*levelFile, levelIndex, apart);
	if (!level || !person || !polygons || !placing) {
		return fail(!level ? level.error().message : !person ? person.error().message + ": --character picks another" : !polygons ? polygons.error().message : placing.error().message);
	}
	if (person->pieces.empty() || !person->pieces.front().skeleton) {
		return fail("mesh " + std::to_string(personMesh + 1) + " of \"" + personText + "\" is no character");
	}
	sim::Ground ground(*polygons);
	const sim::Origin origin{opened->disc, *levelFile, opened->fingerprint, overrides::setsOf(*opened)};
	if (!at && *placing) {
		// Over the ground, and falls to it.
		const formats::Placing &first = **placing;
		at = {first.position[0], first.position[1] + sim::rules::kClimb, first.position[2], first.heading / 0.0174533f};
	}
	// Where the mission has one of the first four, if its scripts do not say.
	const auto named = [&](std::size_t which) -> std::optional<formats::Placing> {
		return about && which < about->people.named.size() ? std::optional(sim::placingOf(about->people.named[which], about->regions)) : std::nullopt;
	};
	if (const auto there = named(formats::Mission::kPlayer); !at && there) {
		at = {there->position[0], there->position[1] + sim::rules::kClimb, there->position[2], there->heading / 0.0174533f};
	}
	if (!at) {
		// Somewhere with ground: over the corner of a polygon in the middle of the list.
		const auto &corner = polygons->empty() ? std::array<float, 3>{} : (*polygons)[polygons->size() / 2].corners.front();
		at = {corner[0], corner[1] + 20, corner[2], 0};
	}
	sim::State state = sim::start(ground, {(*at)[0], (*at)[1], (*at)[2]}, (*at)[3] * 0.0174533f);
	formats::AiGrid ways;
	if (auto grid = library.ways(*levelFile)) {
		ways = std::move(*grid);
	} else if (grid.error().code != assets::ErrorCode::Unsupported) {
		return fail(grid.error().message);
	}
	// The others and what happens, if it is a mission for one player.
	sim::Story story;
	if (seed) {
		const auto &mission = about;
		if (mission) {
			state.people = sim::populate(mission->people, mission->regions, ground, *seed, ways);
			auto places = library.places(*levelFile, levelIndex);
			if (!places) {
				return fail(places.error().message);
			}
			story = {mission->people, mission->regions, std::move(scripts->program), std::move(scripts->variables), std::move(*places), {}};
			story.usables = sim::meaningful(story.mission, story.program, std::move(*usables));
		} else if (mission.error().code != assets::ErrorCode::Unsupported) {
			return fail(mission.error().message);
		}
		const auto type = library.teammate(*levelFile);
		const auto there = library.start(*levelFile, kTeammateName);
		if (!there) {
			return fail(there.error().message);
		}
		if (const auto where = !type ? std::nullopt : *there ? *there : named(formats::Mission::kMate)) {
			const formats::Placing &first = *where;
			const auto support = ground.support(first.position[0], first.position[2], first.position[1] + sim::rules::kClimb);
			// The first after the player, as in the game.
			sim::Person mate{kTeammateName, *type, {first.position[0], support ? support->feet : first.position[1], first.position[2]}, first.heading};
			mate.asleep = false;
			mate.side = sim::kMateSide;
			state.people.insert(state.people.begin(), mate);
		}
	}
	sim::Arsenal arsenal;
	if (const auto arms = library.arms(*levelFile)) {
		arsenal = sim::arsenal(arms->characters, arms->firearms);
		arsenal.falls = apps::falls(library);
	} else if (arms.error().code != assets::ErrorCode::Unsupported) {
		return fail(arms.error().message);
	}
	sim::arm(arsenal, state);
	state.scripts.random ^= seed.value_or(0) << 8;
	state.random = seed.value_or(0);
	story.teammate = kTeammateName;
	story.nodes = level->apart;
	sim::begin(story, state);
	sim::settle(arsenal, state);
	std::optional<apps::Effects> effects;
	assets::Asset looks;
	if (!story.program.scripts.empty()) {
		if (auto shown = library.effects(*levelFile)) {
			effects.emplace(std::move(*shown), story.program);
			looks = library.pictures(std::vector(effects->textures().begin(), effects->textures().end()));
		} else {
			std::fprintf(stderr, "no effects: %s\n", shown.error().message.c_str());
		}
	}
	// What is heard, only in a window.
	std::unique_ptr<apps::Sounds> sounds;
	std::optional<apps::MissionSounds> heard;
	std::optional<apps::Callouts> callouts;
	if (wantSound && picture.empty() && bench == 0 && !story.program.scripts.empty()) {
		auto has = library.sounds(*levelFile);
		auto shown = library.effects(*levelFile);
		if (has && shown) {
			std::vector<std::string> banks = has->banks;
			banks.push_back("ECHO");
			sounds = std::make_unique<apps::Sounds>(library.tree(), true, banks);
			sounds->setVolumes(volumes);
			callouts.emplace(has->voices);
			heard.emplace(std::move(*has), std::move(*shown), story.program);
		} else {
			std::fprintf(stderr, "no sounds: %s\n", (!has ? has.error() : shown.error()).message.c_str());
		}
	}
	const sim::State beginning = state;
	sim::Skipped skipped;
	apps::Crowd crowd(library, *levelFile);
	const auto gather = [&] {
		for (const std::string &what : crowd.gather(state.people)) {
			std::fprintf(stderr, "%s\n", what.c_str());
		}
	};
	gather();
	// Only where there is a mission.
	std::unique_ptr<apps::HudView> hud;
	if (showHud && seed && !story.mission.objectives.empty()) {
		auto view = apps::HudView::open(library.store(), library, *levelFile);
		if (!view) {
			return fail(view.error());
		}
		hud = std::move(*view);
	}
	apps::Character character(library, std::move(*person));
	// With the second weapon, and what can be thrown: only if they are on the disc.
	std::optional<apps::Character> armed;
	std::map<std::uint32_t, assets::Asset> carried;
	if (personText.empty() && arsenal.second) {
		if (auto asset = library.player(*levelFile, true)) {
			armed.emplace(library, std::move(*asset));
		}
	}
	for (std::size_t i = 0; i < arsenal.grenades.size(); ++i) {
		if (auto asset = arsenal.grenades[i].count > 0 ? library.item(*levelFile, arsenal.grenades[i].name) : std::unexpected(assets::Error{})) {
			carried.emplace(kGrenades[i], std::move(*asset));
		}
	}
	apps::Scenery::Things things;
	for (const auto &[key, asset] : carried) {
		things.emplace(key, &asset);
	}
	if (armed) {
		things.emplace(kArmedOtherwise, &armed->asset());
	}
	// All that is drawn: keys of things are among the types.
	const auto known = [&] {
		apps::Scenery::Things all = things;
		for (const auto &[type, other] : crowd.types()) {
			all.emplace(type, &other.asset());
		}
		return all;
	};
	const auto otherwise = [&] { return armed && state.player.second; };
	std::printf("%s, %s: %zu triangles to walk on\n", origin.disc.c_str(), origin.level.c_str(), ground.triangles());

	float height = sim::eyeHeight(state.player.stance);
	sim::Input last;
	const auto objectives = [&] {
		std::vector<sim::Standing> out;
		for (std::size_t i = 0; i < story.mission.objectives.size(); ++i) {
			out.push_back(sim::standing(story, state, i));
		}
		return out;
	};
	bool inverted = false;
	hud::Buttons menu;  // of the team menu, in the step that is
	const auto look = [&](const hud::Buttons &buttons) {
		if (!hud) {
			return;
		}
		const auto mate = std::ranges::find(state.people, kTeammateName, &sim::Person::name);
		const auto aimed = state.player.binoculars ? sim::aimedAt(ground, state.player, 5000) : std::nullopt;
		const auto range = aimed ? std::optional(std::hypot(aimed->at[0] - state.player.position[0], aimed->at[1] - state.player.position[1], aimed->at[2] - state.player.position[2])) : std::nullopt;
		const sim::Offer offer = sim::offered(ground, story, state);
		const bool photo = state.player.binoculars && offer.act == sim::Act::Photo;
		const auto on = sim::aimedAtWhom(ground, arsenal, state);
		const bool ours = !on || mate == state.people.begin() + *on;
		const hud::Over over = ours ? hud::Over::Nobody : sim::hostile(arsenal, state.people[*on]) ? hud::Over::Enemy : hud::Over::Other;
		const auto told = objectives();
		const std::uint32_t place = mate == state.people.end() ? 0 : sim::plantable(ground, story, state);
		const auto usable = std::ranges::find(story.usables, place, &formats::Usable::node);
		const std::uint32_t placeText = place != 0 && usable != story.usables.end() ? usable->text : 0;
		if (const auto done = hud->step(state, {&arsenal, &story, mate == state.people.end() ? nullptr : &*mate, place != 0, over, sim::throwPath(ground, state.player), range, photo, told, buttons, inverted, offer, placeText}); !done) {
			std::fprintf(stderr, "no HUD: %s\n", done.error().c_str());
			hud.reset();
		}
	};
	// What the step's shots and blasts look like.
	const auto show = [&] {
		const sim::Vector eye = sim::eyeOf(state.player, height);
		for (const sim::Shot &shot : state.shots) {
			const bool own = shot.by == sim::kThePlayer;
			if (!own && shot.by >= state.people.size()) {
				continue;
			}
			const apps::Character &shown = own && otherwise() ? *armed : character;
			const auto type = own ? crowd.types().end() : crowd.types().find(state.people[shot.by].type);
			if (!own && type == crowd.types().end()) {
				continue;
			}
			const assets::Asset &asset = own ? shown.asset() : type->second.asset();
			const auto muzzle = own ? shown.muzzle(state.player) : crowd.muzzle(state.people[shot.by]);
			if (muzzle && !asset.quiet) {
				effects->flash(asset.weapon, muzzle->at, muzzle->way, eye);
				effects->smoke(asset.weapon, muzzle->at, muzzle->way, eye);
			}
			const sim::Vector way{shot.to[0] - shot.from[0], shot.to[1] - shot.from[1], shot.to[2] - shot.from[2]};
			const float length = std::hypot(way[0], way[1], way[2]);
			if (shot.who != sim::kNobody) {
				effects->hit(asset.weapon, shot.to, {-way[0], -way[1], -way[2]}, eye);
				continue;
			}
			// A little further than it went, to meet what stopped it.
			const float more = length > 1e-3f ? 1 + 1 / length : 1;
			const auto struck = ground.struck(shot.from, {shot.from[0] + way[0] * more, shot.from[1] + way[1] * more, shot.from[2] + way[2] * more});
			if (struck) {
				const float part = more * struck->part;
				effects->strike(asset.weapon, struck->material, {shot.from[0] + way[0] * part, shot.from[1] + way[1] * part, shot.from[2] + way[2] * part}, struck->normal, eye);
			}
		}
		for (const sim::Vector &where : state.blasts) {
			effects->blast(arsenal.grenades.front().name, where, eye);
		}
		effects->step(sim::rules::kStep);
	};
	// What is heard of the step.
	std::vector<sim::Sounded> asked;
	const auto hear = [&] {
		if (!sounds) {
			asked.clear();
			return;
		}
		const apps::Chase camera = apps::Chase::behind(ground, state.player, height);
		sounds->listen(camera.eye, camera.yaw);
		const auto &own = otherwise() ? armed->asset() : character.asset();
		const std::array<std::uint32_t, 2> thrown{arsenal.grenades[0].name, arsenal.grenades[1].name};
		for (const sim::Shot &shot : state.shots) {
			const bool mine = shot.by == sim::kThePlayer;
			const auto type = mine || shot.by >= state.people.size() ? crowd.types().end() : crowd.types().find(state.people[shot.by].type);
			if (!mine && type == crowd.types().end()) {
				continue;
			}
			const assets::Asset &asset = mine ? own : type->second.asset();
			const float away = std::hypot(shot.from[0] - camera.eye[0], shot.from[1] - camera.eye[1], shot.from[2] - camera.eye[2]);
			if (const auto name = heard->shot(asset.weapon, mine, asset.quiet, away)) {
				sounds->play(*name, mine ? std::nullopt : std::optional(shot.from));
			}
			if (shot.who != sim::kNobody) {
				sounds->play(apps::MissionSounds::intoBody(), shot.to);
				continue;
			}
			const sim::Vector way{shot.to[0] - shot.from[0], shot.to[1] - shot.from[1], shot.to[2] - shot.from[2]};
			const float length = std::hypot(way[0], way[1], way[2]), more = length > 1e-3f ? 1 + 1 / length : 1;
			const sim::Vector beyond{shot.from[0] + way[0] * more, shot.from[1] + way[1] * more, shot.from[2] + way[2] * more};
			if (const auto struck = ground.struck(shot.from, beyond)) {
				for (const std::uint32_t name : heard->strike(asset.weapon, struck->material)) {
					sounds->play(name, shot.to);
				}
			}
		}
		for (const sim::Vector &where : state.blasts) {
			for (const std::uint32_t name : heard->blast(arsenal.grenades.front().name)) {
				sounds->play(name, where);
			}
		}
		for (const apps::MissionSounds::Sound &one : heard->moved(ground, state, own.weapon, thrown)) {
			sounds->play(one.name, one.at, one.part);
		}
		for (const apps::Callouts::Said &one : callouts->heard(ground, state, story.teammate)) {
			sounds->say(one.name, one.at);
		}
		for (const sim::Sounded &one : asked) {
			if (!one.stops) {
				sounds->keep(one.name, one.at);
			} else if (one.name != 0) {
				sounds->end(one.name);
			} else {
				sounds->fade();
			}
		}
		asked.clear();
	};
	const auto quiet = [&] {
		if (sounds) {
			sounds->stop();
			heard->clear();
			callouts->clear();
		}
	};
	const auto advance = [&](sim::Input input) {
		if (inverted && (input.twoSticks || state.player.freeLook)) {
			// What the stick or the look does up and down.
			if (input.twoSticks) {
				input.lookY = static_cast<std::int16_t>(-std::max<int>(input.lookY, -INT16_MAX));
			} else {
				input.stickY = static_cast<std::uint8_t>(255 - input.stickY);
			}
		}
		last = input;
		ground.without(sim::unseen(story, state));
		ground.turn(sim::turns(story, state));
		sim::step(ground, state, input);
		sim::step(ground, arsenal, state, input);
		sim::act(ground, story, state, input);
		sim::think(ground, ways, arsenal, state, story.regions.routes, story.teammate);
		sim::step(story, state, skipped, &ground, &asked);
		const sim::Input moving = sim::going(state.player, input);
		character.step(state.player, sim::wanted(state.player, moving), sim::rules::kStep);
		if (armed) {
			armed->step(state.player, sim::wanted(state.player, moving), sim::rules::kStep);
		}
		crowd.step(state.people, sim::rules::kStep);
		if (effects) {
			show();
		}
		look(menu);
		// As fast as a change of stance takes.
		const float wanted = sim::eyeHeight(state.player);
		height += std::clamp(wanted - height, -0.2f, 0.2f);
		hear();
	};
	const auto fog = [&] {
		const formats::Fog f = level->fog.value_or(formats::Fog{});
		return render::Fog{f.color, f.start, f.end};
	};
	// As far as the level is seen.
	const auto others = [&](const apps::Chase &camera) {
		auto out = crowd.near(state.people, camera.eye, state.player.yaw, level->fog ? level->fog->end : 2000);
		if (otherwise() && !state.player.binoculars) {
			out.push_back({kArmedOtherwise, armed->posed(state.player)});
		}
		for (const sim::Thrown &one : state.thrown) {
			const auto thing = one.sort < kGrenades.size() ? things.find(kGrenades[one.sort]) : things.end();
			if (thing != things.end()) {
				out.push_back({thing->first, {assets::palette(*thing->second, {}, std::vector<convert::Matrix>(thing->second->pieces.size(), apps::tumbled(one))), one.position}});
			}
		}
		return out;
	};
	const auto facts = [&](const render::Device &device, const render::Renderer &renderer, const apps::Chase &camera, float speed, std::optional<float> rate) {
		return apps::Facts{origin.disc + " " + origin.level + (origin.sets.empty() ? "" : ", with " + origin.sets), device.name(), state.tick, state.player, last, camera.eye, speed, rate, settings,
						   renderer.extent(), renderer.samples(), level->fog ? std::optional(fog()) : std::nullopt, objectives(), sim::over(state)};
	};
	const auto clear = [&]() -> std::array<float, 4> {
		const auto c = level->fog ? level->fog->color : std::array{0.25f, 0.3f, 0.35f};
		return {c[0], c[1], c[2], 1};
	};

	render::Phases phases;
	if (!picture.empty() || bench > 0) {
		auto device = render::Device::create({});
		if (!device) {
			return fail(device.error().message);
		}
		auto renderer = render::Renderer::create(**device, settings);
		auto scenery = renderer ? apps::Scenery::make(*renderer, *level, character.asset(), known(), looks) : std::unexpected(renderer.error());
		if (!scenery) {
			return fail(scenery.error().message);
		}
		const apps::HudRelease release(hud);
		if (const auto done = hud ? hud->prepare(*renderer) : std::expected<void, render::Error>{}; !done) {
			return fail(done.error().message);
		}
		advance({});
		for (const auto &[count, input] : script) {
			for (int i = 0; i < count; ++i) {
				advance(input);
			}
		}
		if (hud && page != hud::Page::Playing) {
			hud->show(page);
			for (int k = 0; k < 30; ++k) {
				look({});
			}
		}
		for (long k = 0; k < bench + 30 && bench > 0; ++k) {
			if (k == 30) {
				phases.clear();  // the first pictures make what later ones have
			}
			phases.skip();
			sim::Input around;
			around.twoSticks = true;
			around.lookX = 200;
			advance(around);
			phases.lap("step");
			const apps::Chase camera = apps::Chase::behind(ground, state.player, height);
			const render::Matrix seen = camera.matrix();
			const auto own = character.posed(state.player);
			const auto shown = others(camera);
			phases.lap("people");
			scenery->update(*level, own, shown, sim::unseen(story, state), sim::turns(story, state), !otherwise() && !state.player.binoculars, seen, static_cast<float>(state.tick) * sim::rules::kStep);
			phases.lap("gather");
			if (effects) {
				scenery->add(effects->shown(camera.eye, camera.yaw, camera.pitch), looks);
			}
			phases.lap("effects");
			if (hud && showHud) {
				hud->see(seen);
				scenery->cover(*hud);
			}
			phases.lap("hud");
			if (auto done = renderer->finish(scenery->scene(seen, clear(), fog(), &phases)); !done) {
				return fail(done.error().message);
			}
			phases.count();
		}
		if (bench > 0) {
			const render::Scene drawn = scenery->scene({}, {}, {});
			std::printf("%s: level %zu vertices in %zu batches; sent %zu vertices, drawn %zu batches\n", (*device)->name().c_str(), level->model.vertices.size(), level->model.batches.size(), drawn.vertices.size(), drawn.batches.size());
			phases.print();
			return 0;
		}
		const apps::Chase camera = apps::Chase::behind(ground, state.player, height);
		const render::Matrix seen = camera.matrix();
		scenery->update(*level, character.posed(state.player), others(camera), sim::unseen(story, state), sim::turns(story, state), !otherwise() && !state.player.binoculars, seen, 0);
		if (effects) {
			scenery->add(effects->shown(camera.eye, camera.yaw, camera.pitch), looks);
		}
		if (const auto since = sim::failed(state)) {
			scenery->cover(apps::darken(*since));
		}
		if (hud && showHud) {
			hud->see(seen);
			scenery->cover(*hud);
		}
		if (showControls) {
			platform::Layout usual(scheme);
			scenery->cover(apps::layOut(platform::ControlsPage(usual).lines(platform::Device::Keyboard)));
		} else if (overlay) {
			scenery->cover(apps::layOut(apps::describe(facts(**device, *renderer, camera, 1, std::nullopt))));
		}
		const auto drawn = renderer->render(scenery->scene(seen, clear(), fog()));
		if (!drawn) {
			return fail(drawn.error().message);
		}
		std::ofstream out(picture, std::ios::binary);
		out << "P6\n" << drawn->extent.width << ' ' << drawn->extent.height << "\n255\n";
		for (std::size_t i = 0; i < drawn->rgba.size(); ++i) {
			if (i % 4 != 3) {
				out.put(static_cast<char>(drawn->rgba[i]));
			}
		}
		const sim::Player &p = state.player;
		std::printf("at %.2f %.2f %.2f\n", static_cast<double>(p.position[0]), static_cast<double>(p.position[1]), static_cast<double>(p.position[2]));
		return out.flush() ? 0 : fail(picture + ": cannot write");
	}

	render::Phases *const measured = timed ? &phases : nullptr;
	auto window = platform::Window::create("socom-me", {1440, 816}, fullscreen);
	if (!window) {
		return fail(window.error().message);
	}
	const auto kept = user::dataDirectory();
	const auto controlsFile = kept ? std::optional(*kept / "controls.conf") : std::nullopt;
	auto controls = platform::Controls::create(controlsFile ? platform::readLayout(*controlsFile, scheme) : platform::Layout(scheme));
	if (!controls) {
		return fail(std::string("no gamepads: ") + SDL_GetError());
	}
	std::optional<render::Renderer> renderer;
	std::optional<apps::Scenery> scenery;
	const apps::HudRelease release(hud);
	const auto remake = [&]() -> std::expected<void, render::Error> {
		scenery.reset();
		if (hud) {
			hud->release();
		}
		auto made = render::Renderer::create((*window)->device(), settings);
		if (!made) {
			return std::unexpected(made.error());
		}
		renderer.emplace(std::move(*made));
		auto drawn = apps::Scenery::make(*renderer, *level, character.asset(), known(), looks);
		if (!drawn) {
			return std::unexpected(drawn.error());
		}
		scenery.emplace(std::move(*drawn));
		return hud ? hud->prepare(*renderer) : std::expected<void, render::Error>{};
	};
	if (auto done = remake(); !done) {
		return fail(done.error().message);
	}
	// Where states are saved: one, beside the cache and not on the disc.
	const auto saved = *directory / "quick.save";
	const auto heardSaved = *directory / "quick.sounds";
	advance({});
	float speed = 1, owed = 0;
	// The controls, which the game waits for, and for a while how to see them.
	bool helping = false, hinted = false;
	platform::ControlsPage controlsPage(controls->layout());
	const auto closeControls = [&] {
		helping = false;
		if (controlsPage.takeChanged()) {
			const std::string problem = controlsFile ? platform::writeLayout(*controlsFile, controls->layout()) : "no directory: set XDG_DATA_HOME or HOME, or on Windows LOCALAPPDATA";
			if (!problem.empty()) {
				std::fprintf(stderr, "the controls are not kept: %s\n", problem.c_str());
			}
		}
	};
	constexpr std::uint64_t kHint = 8'000'000'000;
	apps::HudInput pages;
	bool wasPlaying = true;
	std::uint64_t before = SDL_GetTicksNS();
	const std::uint64_t begun = before;
	// How many pictures were shown in the last half second.
	constexpr std::uint64_t kCount = 500'000'000;
	std::uint64_t counted = before, pictures = 0;
	std::optional<float> rate;
	for (long frame = 0; frames < 0 || frame < frames; ++frame) {
		bool again = false;
		SDL_Event event;
		while (SDL_PollEvent(&event)) {
			const auto actions = controls->handle(event);
			if (event.type == SDL_EVENT_QUIT) {
				if (helping) {
					closeControls();
				}
				return 0;
			}
			if (helping) {
				if (controlsPage.handle(event) == platform::ControlsPage::Result::Closed) {
					closeControls();
				}
				continue;
			}
			if (hud) {
				pages.mouse(event, hud->page(), mouseScale(event));
			}
			for (const platform::Action action : actions) {
				if (action == platform::Action::Help) {
					helping = hinted = true;
					controlsPage.show(controls->device());
					break;
				}
				pages.press(action);
				switch (action) {
				case platform::Action::Quit: return 0;
				case platform::Action::Overlay: overlay = !overlay; break;
				case platform::Action::Hud: showHud = !showHud; break;
				case platform::Action::Slow: speed = 0.5f; break;
				case platform::Action::Normal: speed = 1; break;
				case platform::Action::Fast: speed = 2; break;
				case platform::Action::Picture:
					settings = settings == render::Settings::accurate() ? render::Settings::enhanced() : render::Settings::accurate();
					again = true;
					break;
				case platform::Action::Save: {
					const auto bytes = sim::save(state, origin);
					std::ofstream out(saved, std::ios::binary);
					out.write(reinterpret_cast<const char *>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
					std::printf("%s\n", out.flush() ? "saved" : "could not save");
					// What goes on sounding is beside it, as nothing depends on it.
					std::ofstream(heardSaved, std::ios::binary) << (sounds ? sounds->going() : "");
					break;
				}
				case platform::Action::Load: {
					std::ifstream in(saved, std::ios::binary);
					const std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
					const auto loaded = sim::load(std::as_bytes(std::span(text)), origin);
					const bool whole = loaded && sim::fits(story, *loaded);
					if (whole) {
						state = *loaded;
						quiet();
						if (sounds) {
							std::ifstream sounding(heardSaved, std::ios::binary);
							sounds->resume(std::string{std::istreambuf_iterator<char>(sounding), std::istreambuf_iterator<char>()});
						}
						if (effects) {
							effects->clear();
						}
						gather();
						again = true;
					}
					std::printf("%s\n", whole ? "loaded" : loaded ? "of another mission" : loaded.error().c_str());
					break;
				}
				default: break;
				}
			}
			std::fflush(stdout);
		}
		if (again) {
			if (auto done = remake(); !done) {
				return fail(done.error().message);
			}
		}
		const std::uint64_t now = SDL_GetTicksNS();
		// After a long pause, as of a window that is moved, it does not catch up.
		owed += std::min(static_cast<float>(now - before) * 1e-9f, 0.1f) * speed;
		before = now;
		const bool playing = !hud || hud->page() == hud::Page::Playing;
		wasPlaying = wasPlaying && playing && !helping;
		controls->steady(state.player);
		controls->aim(playing);
		controls->capture(!helping && (!hud || hud->page() == hud::Page::Playing || hud->page() == hud::Page::Team));
		if (helping) {
			owed = 0;
		}
		if (hud && hud->page() == hud::Page::Playing) {
			(void)pages.read(controls->layout(), controls->held());
			if (pages.takePause()) {
				hud->show(hud::Page::Pause);
			} else if (pages.takeMap()) {
				hud->show(hud::Page::Map);
			} else if (pages.takeTeam() && !state.player.binoculars && state.player.gun.modeHeld < sim::rules::kModeHeld && state.player.health > 0 && story.teammate != 0) {
				hud->show(hud::Page::Team);
			}
		} else if (hud) {
			const bool mapButton = pages.takeMap(), pauseButton = pages.takePause(), teamButton = pages.takeTeam();
			if (hud->page() == hud::Page::Map ? mapButton : hud->page() == hud::Page::Team ? teamButton : pauseButton) {
				hud->close();
			}
		}
		for (; owed >= sim::rules::kStep; owed -= sim::rules::kStep) {
			wasPlaying = wasPlaying && (!hud || hud->page() == hud::Page::Playing);
			// The team menu takes the buttons, and the mission goes on. It waits while another page is there.
			if (hud && hud->page() == hud::Page::Team) {
				const sim::Input all = controls->read();
				sim::Input input;
				input.stickX = all.stickX;
				input.stickY = all.stickY;
				input.twoSticks = all.twoSticks;
				input.lookX = all.lookX;
				input.lookY = all.lookY;
				menu = pages.read(controls->layout(), controls->held());
				advance(input);
				menu = {};
				const auto order = hud ? hud->takeOrder() : std::nullopt;
				if (order) {
					sim::tell(ground, state, story.teammate, static_cast<sim::Order>(*order), sim::plantable(ground, story, state));
					if (const auto said = callouts && sounds ? callouts->ordered(state, story.teammate, static_cast<sim::Order>(*order)) : std::nullopt) {
						sounds->say(said->name, said->at);
					}
				}
				if (hud && (hud->takeClosed() || state.player.health <= 0)) {
					hud->show(hud::Page::Playing);
				}
				continue;
			}
			if (!hud || hud->page() == hud::Page::Playing) {
				// What was pressed on a page is not for what comes after it.
				if (!std::exchange(wasPlaying, true)) {
					controls->forget();
				}
				advance(controls->read());
				continue;
			}
			look(pages.read(controls->layout(), controls->held()));
			const auto choice = hud ? hud->takeChoice() : std::nullopt;
			if (choice == apps::HudView::Choice::Abort) {
				return 0;
			}
			if (choice == apps::HudView::Choice::Invert) {
				inverted = !inverted;
			} else if (choice) {
				if (choice == apps::HudView::Choice::Restart) {
					state = beginning;
					quiet();
					if (effects) {
						effects->clear();
					}
					gather();
					again = true;
					hud->show(hud::Page::Playing);
				} else {
					hud->close();
				}
			}
			if (hud && hud->takeClosed()) {
				hud->show(hud::Page::Playing);
			}
		}
		if (std::exchange(again, false)) {
			if (auto done = remake(); !done) {
				return fail(done.error().message);
			}
		}
		if (sim::over(state)) {
			std::printf("mission won\n");
			if (const auto equity = sim::earned(state); equity && !result.empty()) {
				if (const auto done = apps::writeResult(result, {*equity}); !done) {
					std::fprintf(stderr, "%s\n", done.error().c_str());
				}
			}
			return apps::kWon;
		}
		if (sim::lost(state)) {
			std::printf("mission lost\n");
			return apps::kLost;
		}
		if (sounds) {
			for (const std::uint32_t name : hud ? hud->takeSounds() : std::vector<std::uint32_t>{}) {
				sounds->play(name);
			}
			sounds->step();
		}
		render::lap(measured, "step");
		++pictures;
		if (now - counted >= kCount) {
			rate = static_cast<float>(pictures) * 1e9f / static_cast<float>(now - counted);
			pictures = 0;
			counted = now;
		}
		const apps::Chase camera = apps::Chase::behind(ground, state.player, height);
		const render::Matrix seen = camera.matrix();
		const auto own = character.posed(state.player);
		const auto shown = others(camera);
		render::lap(measured, "people");
		scenery->update(*level, own, shown, sim::unseen(story, state), sim::turns(story, state), !otherwise() && !state.player.binoculars, seen, static_cast<float>(state.tick) * sim::rules::kStep);
		render::lap(measured, "gather");
		if (effects) {
			scenery->add(effects->shown(camera.eye, camera.yaw, camera.pitch), looks);
		}
		render::lap(measured, "effects");
		if (const auto since = sim::failed(state)) {
			scenery->cover(apps::darken(*since));
		}
		if (hud && showHud) {
			hud->see(seen);
			scenery->cover(*hud);
		}
		if (helping) {
			scenery->cover(apps::layOut(controlsPage.lines()));
		} else if (overlay) {
			scenery->cover(apps::layOut(apps::describe(facts((*window)->device(), *renderer, camera, speed, rate))));
		} else if (!hinted && now - begun < kHint) {
			scenery->cover(apps::layOut({platform::hint(controls->layout(), controls->device())}));
		}
		render::lap(measured, "hud");
		if (auto done = (*window)->present(*renderer, scenery->scene(seen, clear(), fog(), measured)); !done) {
			return fail(done.error().message);
		}
		phases.count();
		if (measured != nullptr && frame == 30) {
			phases.clear();  // the first pictures make what later ones have
		}
	}
	if (measured != nullptr) {
		std::printf("%s\n", (*window)->device().name().c_str());
		phases.print();
	}
	return 0;
}
