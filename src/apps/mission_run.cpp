#include "game/open.h"
#include "game/profile.h"
#include "mission_run.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>

#include "character.h"
#include "chase.h"
#include "campaign.h"
#include "results.h"
#include "fuzz.h"
#include "hud_input.h"
#include "ftb1_hud_view.h"
#include "hud_view.h"
#include "acts.h"
#include "leaving.h"
#include "scenes.h"
#include "callouts.h"
#include "mission_music.h"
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
#include "sim/ai_doors.h"
#include "sim/combat.h"
#include "sim/concealment.h"
#include "sim/people.h"
#include "sim/rules.h"
#include "sim/save.h"
#include "sim/story.h"
#include "sim/tally.h"


namespace socom::apps {

namespace {

const std::uint32_t kTeammateName = formats::nameHash("able2");

int fail(const std::string &message) {
	std::fprintf(stderr, "%s\n", message.c_str());
	return 1;
}

std::optional<std::string> findFile(assets::Library &library, const std::string &part, bool level) {
	for (const std::string &file : library.files()) {
		const auto entries = file.contains(part) ? library.entries(file) : std::unexpected(disc::Error{});
		if (entries && !entries->empty() && (entries->front().type == "ISLE") == level) {
			return file;
		}
	}
	return std::nullopt;
}

// Other things that are drawn as people are: keys among the types.
constexpr std::uint32_t kArmedOtherwise = 0xFFFFFFFE, kLaunching = 0xFFFFFFFD, kMine = 0xFFFFFFFC;
constexpr std::array<std::uint32_t, 5> kGrenades{0xFFFFFFF0, 0xFFFFFFF1, 0xFFFFFFF2, 0xFFFFFFF3, 0xFFFFFFF4};  // and what the two weapons and a launcher fire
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

// What is asked before the mission is left, and what it comes to.
std::vector<std::string> whatIsLeft(bool alone) {
	return alone ? std::vector<std::string>{"Quit the game?", "What you did not save is lost."} : std::vector<std::string>{"Leave the mission?", "It counts as left, and you are back in the menus."};
}

// The window may go on after the mission, so it gives back the mouse.
struct MouseRelease {
	platform::Controls &controls;
	explicit MouseRelease(platform::Controls &of) : controls(of) {}
	MouseRelease(const MouseRelease &) = delete;
	MouseRelease &operator=(const MouseRelease &) = delete;
	~MouseRelease() { controls.capture(false); }
};

}  // namespace

int runMission(MissionOptions options, platform::Window *given) {
	auto &frames = options.frames;
	auto &bench = options.bench;
	auto &timed = options.timed;
	auto &overlay = options.overlay;
	auto &showHud = options.showHud;
	auto &wantSound = options.wantSound;
	auto &fullscreen = options.fullscreen;
	auto &showControls = options.showControls;
	auto &volumes = options.volumes;
	auto &page = options.page;
	auto &scheme = options.scheme;
	auto &script = options.script;
	auto &image = options.image;
	auto &levelText = options.levelText;
	auto &picture = options.picture;
	auto &personText = options.personText;
	auto &result = options.result;
	auto &personMesh = options.personMesh;
	auto &at = options.at;
	auto &seed = options.seed;
	auto &settings = options.settings;
	auto &files = options.files;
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
	// How the game's player moves and looks.
	const auto profile = game::profileFor(opened->disc);
	const auto rules = profile ? (*profile)->rules() : std::unexpected(profile.error());
	if (!rules) {
		return fail(rules.error().message);
	}
	// And how its shots scatter, by the game's own model.
	const sim::Scatter &scatter = (*profile)->scatter();
	auto read = game::libraryOver(std::move(opened->tree), opened->disc, std::move(*store));
	if (!read) {
		return fail(read.error().message);
	}
	const auto owned = std::move(*read);
	assets::Library &library = *owned;
	library.setDynamic(options.dynamic);
	library.setItems(options.items);
	const auto levelFile = findFile(library, levelText, true);
	if (!levelFile) {
		return fail("no level has \"" + levelText + "\" in its path");
	}
	const std::size_t levelIndex = library.entries(*levelFile)->front().index;
	auto about = library.mission(*levelFile);
	if (options.dynamic) {
		if (!about || !seed) {
			return fail(!about ? about.error().message : "a dynamic mission is made up by a seed");
		}
		about->people = sim::makeUp(std::move(about->people), *seed);
	}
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
	// What was saved of one made up otherwise, or with other things in the hands, is of another mission.
	const sim::Origin origin{opened->disc, sim::levelOf(*levelFile, options.dynamic ? seed : std::nullopt, options.items), opened->fingerprint, overrides::setsOf(*opened)};
	const bool put = at.has_value();
	if (!at && *placing) {
		// Over the ground, and falls to it.
		const formats::Placing &first = **placing;
		at = {first.position[0], first.position[1] + sim::rules::kClimb, first.position[2], first.heading / 0.0174533f};
	}
	// Where the mission has the player or the teammate, if its scripts do not say.
	const auto named = [&](std::size_t which) -> std::optional<formats::Placing> {
		return about && which < about->people.named.size() ? std::optional(sim::placingOf(about->people.named[which], about->regions)) : std::nullopt;
	};
	if (const auto there = named(about ? about->people.team.player : formats::Mission::kPlayer); !at && there) {
		at = {there->position[0], there->position[1] + sim::rules::kClimb, there->position[2], there->heading / 0.0174533f};
	}
	if (!at) {
		// Somewhere with ground: over the corner of a polygon in the middle of the list.
		const auto &corner = polygons->empty() ? std::array<float, 3>{} : (*polygons)[polygons->size() / 2].corners.front();
		at = {corner[0], corner[1] + 20, corner[2], 0};
	}
	sim::State state = sim::beginMission(ground, {(*at)[0], (*at)[1], (*at)[2]}, (*at)[3] * 0.0174533f);
	const auto concealment = library.concealment(*levelFile);
	if (!concealment || concealment->characters.empty()) {
		return fail(!concealment ? concealment.error().message : *levelFile + ": no characters, so nothing of how hidden they are");
	}
	sim::Hiding hiding{sim::lightOfLevel(*levelFile), concealment->level, concealment->characters.front().second, {concealment->characters.begin(), concealment->characters.end()}};
	formats::AiGrid ways;
	if (auto grid = library.ways(*levelFile)) {
		ways = std::move(*grid);
	} else if (grid.error().code != assets::ErrorCode::Unsupported) {
		return fail(grid.error().message);
	}
	// The grid that people find their way on: the disc's, as scripts have painted it since (sim::painted).
	formats::AiGrid paintedWays = ways;
	std::vector<sim::Painted> paintedFrom;
	// The player's side, whose types of character are no targets: the mission's teams, and the teammate chosen.
	const std::vector<std::uint32_t> teams = about ? sim::sideOf(about->people) : std::vector<std::uint32_t>{};
	std::optional<std::uint32_t> mateType;
	const auto sideFor = [&](const formats::Characters &characters) {
		std::vector<std::uint32_t> out = teams;
		if (out.empty() && !characters.types.empty()) {
			out.push_back(characters.types.front().name);
		}
		if (mateType && !std::ranges::contains(out, *mateType)) {
			out.push_back(*mateType);
		}
		return out;
	};
	// The others and what happens, if it is a mission for one player.
	sim::Story story;
	if (seed) {
		const auto &mission = about;
		if (mission) {
			state.people = sim::populate(mission->people, mission->regions, ground, *seed, ways);
			if (rules->waking.teams) {
				for (sim::Person &one : state.people) {
					one.asleep = false;  // until a team command makes them dormant (sim::rules::Waking::teams)
				}
			}
			auto places = library.places(*levelFile, levelIndex);
			if (!places) {
				return fail(places.error().message);
			}
			story = {mission->people, mission->regions, std::move(scripts->program), std::move(scripts->variables), std::move(*places), {}};
			story.usables = sim::meaningful(story.mission, story.program, std::move(*usables));
			story.ways = ways;
		} else if (mission.error().code != assets::ErrorCode::Unsupported) {
			return fail(mission.error().message);
		}
		const auto type = library.teammate(*levelFile, options.sidekick);
		const auto there = library.start(*levelFile, kTeammateName);
		if (!there) {
			return fail(there.error().message);
		}
		if (const auto where = !type ? std::nullopt : *there ? *there : named(about ? about->people.team.mate : formats::Mission::kMate)) {
			const formats::Placing &first = *where;
			// The first after the player, as in the game, standing as the others do, not resting on an edge beside them in the air.
			sim::Person mate{kTeammateName, *type, sim::standingAt(ground, first.position), first.heading};
			mate.asleep = false;
			mate.side = sim::kMateSide;
			mateType = mate.type;
			if (options.mateAt) {
				mate.position = {(*options.mateAt)[0], (*options.mateAt)[1], (*options.mateAt)[2]};
			}
			state.people.insert(state.people.begin(), mate);
		}
	}
	sim::Arsenal arsenal;
	// What the player carries, for a supply drop's armory to change.
	assets::Loadout loadout;
	if (const auto arms = library.arms(*levelFile)) {
		arsenal = sim::arsenal(arms->characters, arms->firearms, sideFor(arms->characters), *rules);
		arsenal.falls = apps::falls(library);
		arsenal.mate = kTeammateName;
		if (!arms->characters.types.empty()) {
			const auto &items = arms->characters.types.front().items;
			std::copy_n(items.begin(), std::min(items.size(), loadout.items.size()), loadout.items.begin());
		}
	} else if (arms.error().code != assets::ErrorCode::Unsupported) {
		return fail(arms.error().message);
	}
	auto armoryLoaded = assets::loadArmory(library.tree());
	const assets::Armory *armory = armoryLoaded ? &*armoryLoaded : nullptr;
	sim::arm(scatter, arsenal, state);
	state.scripts.random ^= seed.value_or(0) << 8;
	state.random = seed.value_or(0);
	story.teammate = kTeammateName;
	story.nodes = level->apart;
	story.acts = apps::acts(library, sim::actions(story.program));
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
	std::optional<apps::MissionMusic> music;
	apps::Danger danger;
	if (wantSound && picture.empty() && bench == 0 && !story.program.scripts.empty()) {
		auto has = library.sounds(*levelFile);
		auto shown = library.effects(*levelFile);
		if (has && shown) {
			for (const std::string &what : has->missing) {
				std::fprintf(stderr, "not heard: %s (O48)\n", what.c_str());
			}
			std::vector<std::string> banks;
			for (const std::string &bank : has->banks) {
				banks.push_back(apps::bankFile(bank, options.sidekick));
			}
			banks.push_back("ECHO");
			sounds = std::make_unique<apps::Sounds>(library.tree(), *(*profile)->assets().readers.sounds, true, banks);
			sounds->setVolumes(volumes);
			callouts.emplace(has->voices);
			const auto sequences = [&](const std::vector<std::uint32_t> &names) {
				std::vector<apps::MissionMusic::Sequence> all;
				for (const std::uint32_t name : names) {
					all.push_back(sounds->sequence(name));
				}
				return all;
			};
			music.emplace(sequences(has->music.calm), sequences(has->music.fight));
			heard.emplace(std::move(*has), std::move(*shown), story.program);
		} else {
			std::fprintf(stderr, "no sounds: %s\n", (!has ? has.error() : shown.error()).message.c_str());
		}
	}
	state.called.strikes = options.strikes;
	state.called.drops = options.drops;
	const sim::State beginning = state;
	sim::Skipped skipped;
	apps::Crowd crowd(library, *levelFile, *rules);
	const auto gather = [&] {
		for (const std::string &what : crowd.gather(state.people)) {
			std::fprintf(stderr, "%s\n", what.c_str());
		}
	};
	gather();
	// Only where there is a mission.
	std::unique_ptr<apps::HudView> hud;
	std::unique_ptr<apps::Ftb1HudView> model;  // Fireteam Bravo 1's, which is a model and no movies
	if (showHud && seed && !story.mission.objectives.empty()) {
		switch ((*profile)->title()) {
		case game::Title::Ftb2: {
			auto view = apps::HudView::open(library.store(), library, *levelFile);
			if (!view) {
				return fail(view.error());
			}
			hud = std::move(*view);
			hud->picture(library, *levelFile, arsenal);
			break;
		}
		case game::Title::Ftb1: {
			auto view = apps::Ftb1HudView::open(library, *levelFile);
			if (!view) {
				return fail(view.error());
			}
			model = std::move(*view);
			break;
		}
		}
	}
	// The pages of whichever HUD there is.
	const auto paged = [&]() -> apps::Paged * { return hud ? static_cast<apps::Paged *>(hud.get()) : model.get(); };
	apps::Character character(library, std::move(*person));
	// With the second weapon, and what can be thrown: only if they are on the disc.
	std::optional<apps::Character> armed;
	std::map<std::uint32_t, assets::Asset> carried;
	if (personText.empty() && arsenal.second) {
		if (auto asset = library.player(*levelFile, true)) {
			armed.emplace(library, std::move(*asset));
		}
	}
	// And with a launcher in the hands.
	std::optional<apps::Character> launching;
	if (personText.empty() && arsenal.rounds[2].speed > 0) {
		if (auto asset = library.player(*levelFile, false, arsenal.rounds[2].name)) {
			launching.emplace(library, std::move(*asset));
		}
	}
	for (std::size_t i = 0; i < arsenal.grenades.size(); ++i) {
		if (auto asset = arsenal.grenades[i].count > 0 ? library.item(*levelFile, arsenal.grenades[i].name) : std::unexpected(assets::Error{})) {
			carried.emplace(kGrenades[i], std::move(*asset));
		}
	}
	for (std::size_t i = 0; i < arsenal.rounds.size(); ++i) {
		if (auto asset = arsenal.rounds[i].speed > 0 ? library.round(*levelFile, arsenal.rounds[i].name) : std::unexpected(assets::Error{})) {
			carried.emplace(kGrenades[sim::kFired + i], std::move(*asset));
		}
	}
	// docs/re/weapons.md: a Claymore that was laid.
	if (auto asset = arsenal.mines > 0 ? library.item(*levelFile, arsenal.mineName) : std::unexpected(assets::Error{})) {
		carried.emplace(kMine, std::move(*asset));
	}
	apps::Scenery::Things things;
	for (const auto &[key, asset] : carried) {
		things.emplace(key, &asset);
	}
	if (armed) {
		things.emplace(kArmedOtherwise, &armed->asset());
	}
	if (launching) {
		things.emplace(kLaunching, &launching->asset());
	}
	const std::vector<assets::Library::Prop> props = library.props(*levelFile);
	for (const auto &prop : props) {
		things.emplace(prop.thing.nodes.front().hash, &prop.asset);
	}
	// All that is drawn: keys of things are among the types.
	const auto known = [&] {
		apps::Scenery::Things all = things;
		for (const auto &[type, other] : crowd.types()) {
			all.emplace(type, &other.asset());
		}
		return all;
	};
	// Who is drawn in place of the player as they are made, with something else in the hands.
	const auto instead = [&]() -> apps::Character * {
		if (launching && state.player.hands == sim::Hands::Launcher) {
			return &*launching;
		}
		return armed && state.player.second ? &*armed : nullptr;
	};
	const auto otherwise = [&] { return instead() != nullptr; };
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
	sim::Assist assist = options.assist;
	hud::Buttons menu;  // of the team menu, in the step that is
	const auto look = [&](const hud::Buttons &buttons) {
		const auto mate = std::ranges::find(state.people, kTeammateName, &sim::Person::name);
		if (model) {
			model->step(state, mate == state.people.end() ? nullptr : &*mate, &arsenal, &story);
			model->press(buttons);
		}
		if (!hud) {
			return;
		}
		const auto aimed = state.player.binoculars || sim::zoomed(state.player) ? sim::aimedAt(ground, state.player, 5000) : std::nullopt;
		const auto range = aimed ? std::optional(std::hypot(aimed->at[0] - state.player.position[0], aimed->at[1] - state.player.position[1], aimed->at[2] - state.player.position[2])) : std::nullopt;
		const sim::Offer offer = sim::offered(ground, *rules, story, state);
		const bool photo = state.player.binoculars && offer.act == sim::Act::Photo;
		const auto on = sim::aimedAtWhom(ground, *rules, arsenal, state);
		const bool ours = !on || mate == state.people.begin() + *on;
		const hud::Over over = ours ? hud::Over::Nobody : sim::hostile(arsenal, state.people[*on]) ? hud::Over::Enemy : hud::Over::Other;
		const auto told = objectives();
		const std::uint32_t place = mate == state.people.end() ? 0 : sim::plantable(ground, story, state);
		const auto usable = std::ranges::find(story.usables, place, &formats::Usable::node);
		const std::uint32_t placeText = place != 0 && usable != story.usables.end() ? usable->text : 0;
		if (const auto done = hud->step(state, {&arsenal, &scatter, &story, mate == state.people.end() ? nullptr : &*mate, place != 0, over, sim::throwPath(ground, state.player), range, photo, told, buttons, inverted, offer, options.strikes, placeText, options.drops}); !done) {
			std::fprintf(stderr, "no HUD: %s\n", done.error().c_str());
			hud.reset();
		}
	};
	// What the step's shots and blasts look like, and what else goes off, as it was before the step.
	std::vector<sim::Thrown> flying;
	std::vector<sim::Lit> lit;  // of the step, for the effects
	const auto show = [&] {
		const sim::Vector eye = sim::eyeOf(state.player, height);
		for (const sim::Shot &shot : state.shots) {
			const bool own = shot.by == sim::kThePlayer;
			if (!own && shot.by >= state.people.size()) {
				continue;
			}
			const apps::Character &shown = own && otherwise() ? *instead() : character;
			const auto type = own ? crowd.types().end() : crowd.types().find(state.people[shot.by].type);
			if (!own && type == crowd.types().end()) {
				continue;
			}
			const assets::Asset &asset = own ? shown.asset() : type->second.asset();
			const auto muzzle = own ? shown.muzzle(state.player) : crowd.muzzle(state.people[shot.by]);
			if (muzzle) {
				effects->fire(asset.weapon, asset.quiet, own, muzzle->at, muzzle->way, eye);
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
		for (const sim::Thrown &one : apps::wentOff(flying)) {
			if (one.sort < arsenal.grenades.size() && (arsenal.grenades[one.sort].dazzles || arsenal.grenades[one.sort].gas || arsenal.grenades[one.sort].smoke || arsenal.grenades[one.sort].knocks)) {
				effects->blast(arsenal.grenades[one.sort].name, one.position, eye);
			}
		}
		for (const sim::Lit &one : lit) {
			effects->source(one);
		}
		flying = state.thrown;
		effects->step(sim::rules::kStep);
	};
	// Behind the player, or where a scene has it.
	const auto cameraNow = [&] {
		const auto shot = apps::sceneCamera(story, state);
		return shot ? apps::Chase{shot->eye, shot->yaw, shot->pitch, (*profile)->viewScale()}
					: apps::Chase::behind(ground, *rules, state.player, height, (*profile)->viewScale());
	};
	const auto ownNow = [&] {
		const auto acts = apps::scenePose(character.asset(), story, state, apps::kScenePlayer);
		return acts ? *acts : character.posed(state.player);
	};
	// What is heard of the step.
	std::vector<sim::Sounded> asked;
	const auto hear = [&] {
		if (!sounds) {
			asked.clear();
			return;
		}
		const apps::Chase camera = cameraNow();
		sounds->listen(camera.eye, camera.yaw);
		const auto &own = otherwise() ? instead()->asset() : character.asset();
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
		if (const auto change = heard->ambience(ground, state); change.begins != 0) {
			if (change.ends != 0) {
				sounds->end(change.ends);
			}
			sounds->play(change.begins);
		}
		for (const apps::Callouts::Said &one : callouts->heard(ground, state, story.teammate)) {
			sounds->say(one.name, one.at);
		}
		// Those who fight the player's side. Others who have noticed something and do not fight are none here, as the engine's enemies either fight or do not.
		const auto fighting = std::ranges::count_if(state.people, [](const sim::Person &one) { return !one.asleep && one.health > 0 && one.mind.alarmed && (one.side & sim::kFriend) == 0; });
		const bool fight = danger.step(static_cast<std::uint32_t>(fighting), 0, sim::rules::kStep);
		const auto asks = music->step(fight, sounds->musicPlaying(), sim::rules::kStep);
		if (asks.fade) {
			sounds->fadeMusic();
		}
		if (asks.begin != 0) {
			sounds->music(asks.begin);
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
			music->clear();
			danger.clear();
		}
	};
	const auto advance = [&](sim::Input input) {
		state.assist = assist;
		if (inverted && (input.twoSticks || state.player.freeLook)) {
			// What the stick or the look does up and down.
			if (input.twoSticks) {
				input.lookY = static_cast<std::int16_t>(-std::max<int>(input.lookY, -INT16_MAX));
			} else {
				input.stickY = static_cast<std::uint8_t>(255 - input.stickY);
			}
		}
		const sim::Input before = last;
		last = input;
		ground.without(sim::unseen(story, state));
		ground.turn(sim::turns(story, state));
		// Who is put somewhere by hand is not for scenes, and they do not move them.
		const bool passed = state.scene.script != 0 && (put || bench > 0);
		const sim::Player kept = state.player;
		if (state.called.supplying) {
			// The mission stands still while the drop's armory is open. Without a HUD to show it, Circle leaves it, which is ours.
			if (!hud && input.circle && !before.circle) {
				sim::leaveDrop(state);
			}
			return;
		}
		if (state.scene.script != 0) {
			// Nobody else does anything. Cross ends it, as it is pressed anew.
			if (passed || (input.fire && !before.fire)) {
				sim::skipScene(story, state);
				if (sounds) {
					sounds->fade();
				}
			}
		} else {
			sim::step(ground, *rules, state, input);
			const std::vector<bool> living = sim::alive(state);
			sim::step(ground, *rules, scatter, arsenal, state, input);
			const auto teammate = std::ranges::find(state.people, story.teammate, &sim::Person::name);
			sim::count(state, living, story.teammate != 0 && teammate != state.people.end() ? static_cast<std::uint32_t>(teammate - state.people.begin()) : sim::kNobody);
			sim::act(ground, *rules, story, state, input);
			sim::openDoors(story, state);
			if (state.painted != paintedFrom) {
				paintedWays = sim::painted(ways, state);
				paintedFrom = state.painted;
			}
			sim::think(ground, paintedWays, arsenal, state, story.regions.routes, story.teammate, sim::shutDoors(ground, story, state), rules->waking, rules->underFire, rules->mateSight);
			sim::hide(hiding, paintedWays, state, sim::rules::kStep);
		}
		lit.clear();
		sim::step(story, *rules, state, skipped, &ground, &asked, &lit);
		if (passed) {
			state.player = kept;
		}
		const sim::Input moving = sim::going(state.player, input);
		character.step(state.player, sim::wanted(*rules, state.player, moving), sim::rules::kStep);
		if (armed) {
			armed->step(state.player, sim::wanted(*rules, state.player, moving), sim::rules::kStep);
		}
		if (launching) {
			launching->step(state.player, sim::wanted(*rules, state.player, moving), sim::rules::kStep);
		}
		sim::noteAwake(*rules, state);
		crowd.step(state.people, sim::rules::kStep);
		if (effects) {
			show();
		}
		look(menu);
		// As fast as a change of stance takes.
		const float wanted = apps::withHips(sim::cameraHeight(*rules, state.player), state.player, character.hips());
		height += std::clamp(wanted - height, -0.2f, 0.2f);
		hear();
	};
	// A level without fog (FTB1's: none is read yet) is drawn without; formats::Fog{} would fog it all from 0 to 1.
	const auto fog = [&] { return level->fog ? render::Fog{level->fog->color, level->fog->start, level->fog->end} : render::Fog{}; };
	// As far as the level is seen.
	const auto others = [&](const apps::Chase &camera) {
		std::vector<sim::Person> there = state.people;
		std::vector<apps::Crowd::Shown> acting;
		if (state.scene.script != 0) {
			// Who acts in a scene stands as it says, and not where they are.
			std::erase_if(there, [&](const sim::Person &one) {
				const auto type = crowd.types().find(one.type);
				auto posed = type == crowd.types().end() ? std::nullopt : apps::scenePose(type->second.asset(), story, state, one.name);
				if (posed) {
					acting.push_back({one.type, std::move(*posed)});
				}
				return posed.has_value();
			});
			for (const auto &prop : props) {
				if (auto posed = apps::scenePose(prop, story, state)) {
					acting.push_back({prop.thing.nodes.front().hash, std::move(*posed)});
				}
			}
		}
		auto out = crowd.near(there, camera.eye, camera.yaw, level->fog ? level->fog->end : 2000);
		out.insert(out.end(), std::make_move_iterator(acting.begin()), std::make_move_iterator(acting.end()));
		if (otherwise() && !state.player.binoculars && state.player.scope == 0) {
			out.push_back({armed && instead() == &*armed ? kArmedOtherwise : kLaunching, instead()->posed(state.player)});
		}
		for (const sim::Thrown &one : state.thrown) {
			const auto thing = one.item == 0 && one.sort < kGrenades.size() ? things.find(kGrenades[one.sort]) : things.end();
			if (thing != things.end()) {
				out.push_back({thing->first, {assets::palette(*thing->second, {}, std::vector<convert::Matrix>(thing->second->pieces.size(), one.sort >= sim::kFired ? apps::pointed(one) : apps::tumbled(one))), one.position, apps::Character::Posed{}.reach}});
			}
		}
		if (const auto mine = things.find(kMine); mine != things.end()) {
			// docs/re/weapons.md: its lettered front faces where the player looked. The model's front is along +z, so it is turned the other way from a character.
			for (const sim::Mine &one : state.mines) {
				out.push_back({kMine, {assets::palette(*mine->second, {}, std::vector<convert::Matrix>(mine->second->pieces.size(), apps::turned(one.yaw + sim::rules::kHalfTurn))), one.at, apps::Character::Posed{}.reach}});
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
		const apps::Ftb1HudRelease releaseModel(model);
		if (const auto done = hud ? hud->prepare(*renderer) : model ? model->prepare(*renderer) : std::expected<void, render::Error>{}; !done) {
			return fail(done.error().message);
		}
		advance({});
		std::optional<apps::fuzz::Watch> watch;
		std::size_t told = 0;
		// SOCOM_TRACE=N prints where the player and the teammate are every N steps of what --do says, and how far the teammate is above what is under them, its health, what is offered (sim::Act), and whether the mission has failed or is lost:
		// a way to find one that stands on what they cannot climb.
		const long every = std::getenv("SOCOM_TRACE") != nullptr ? std::atol(std::getenv("SOCOM_TRACE")) : 0;
		long traced = 0;
		const auto play = [&] {
			for (std::size_t part = 0; part < script.size(); ++part) {
				const auto &[count, input] = script[part];
				for (const auto &[before, order] : options.orders) {
					if (before == part) {
						sim::tell(ground, state, story.teammate, order, sim::plantable(ground, story, state));
					}
				}
				for (int i = 0; i < count; ++i) {
					advance(input);
					if (watch) {
						for (const std::string &what : watch->look(state)) {
							if (++told <= 60) {
								std::printf("anomaly %s\n", what.c_str());
							}
						}
					}
					if (every > 0 && ++traced % every == 0) {
						const sim::Vector &p = state.player.position;
						std::printf("trace %ld player %.1f %.1f %.1f", traced, static_cast<double>(p[0]), static_cast<double>(p[1]), static_cast<double>(p[2]));
						if (const auto mate = std::ranges::find(state.people, kTeammateName, &sim::Person::name); mate != state.people.end()) {
							const sim::Vector &m = mate->position;
							const auto below = ground.support(m[0], m[2], m[1] - 0.5f);
							std::printf(" mate %.1f %.1f %.1f over %.1f health %.3f", static_cast<double>(m[0]), static_cast<double>(m[1]), static_cast<double>(m[2]), below ? static_cast<double>(m[1] - below->feet) : -1.0,
										static_cast<double>(mate->health));
						}
						const auto failing = sim::failed(state);
						// SOCOM_TRACE_VARIABLE=HASH, in hexadecimal, adds a variable of the scripts, as an objective's.
						if (const char *traceVariable = std::getenv("SOCOM_TRACE_VARIABLE"); traceVariable != nullptr) {
							const auto hash = static_cast<std::uint32_t>(std::strtoul(traceVariable, nullptr, 16));
							std::printf(" variable %08x %d", hash, state.scripts.variables.contains(hash) ? static_cast<int>(sim::value(state, hash)) : -1);
						}
						std::printf(" offer %d player's health %.3f%s%s\n", static_cast<int>(sim::offered(ground, *rules, story, state).act), static_cast<double>(state.player.health), failing ? " failed" : "", sim::lost(state) ? " lost" : "");
						// And who else is within SOCOM_TRACE_NEAR of the player, by their place in the list: to compare what enemies do with the game's.
						const float near = std::getenv("SOCOM_TRACE_NEAR") != nullptr ? std::strtof(std::getenv("SOCOM_TRACE_NEAR"), nullptr) : 0;
						for (std::size_t k = 0; k < state.people.size(); ++k) {
							const sim::Person &one = state.people[k];
							if (near > 0 && one.name != kTeammateName && std::hypot(one.position[0] - p[0], one.position[1] - p[1], one.position[2] - p[2]) <= near) {
								std::printf("  %zu at %.1f %.1f %.1f health %.3f%s\n", k, static_cast<double>(one.position[0]), static_cast<double>(one.position[1]), static_cast<double>(one.position[2]),
								            static_cast<double>(one.health), one.mind.alarmed ? " alarmed" : "");
							}
						}
					}
				}
			}
		};
		// --fuzz or --replay: seeded input, watched, in place of the script. Each seed of a range starts from the state the mission began with.
		if (options.fuzz || !options.replay.empty()) {
			std::optional<apps::fuzz::Script> replayed;
			if (!options.replay.empty()) {
				std::ifstream in(options.replay);
				auto parsed = apps::fuzz::read(std::string{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()});
				if (!parsed) {
					return fail(options.replay + ": " + parsed.error());
				}
				replayed = std::move(*parsed);
			}
			std::optional<std::array<std::array<float, 3>, 2>> box;
			if (!story.regions.maps.empty()) {
				box = {story.regions.maps.front().low, story.regions.maps.front().high};
			}
			// The runs begin in play, not in the scenes a mission opens with, which may begin some steps in: the simulation stands still in them,
			// and the end of one puts a player who was placed back where the mission has them. Cross, pressed anew, ends a scene; play has begun
			// when a second goes by without one.
			sim::Input cross;
			cross.fire = true;
			int calm = 0;
			for (int k = 0; k < 1800 && calm < 30; ++k) {
				advance(state.scene.script != 0 && !last.fire ? cross : sim::Input{});
				calm = state.scene.script == 0 ? calm + 1 : 0;
			}
			if (calm < 30) {
				return fail("--fuzz: the mission's opening scenes did not end with Cross");
			}
			const sim::State begun = state;
			const sim::Input lastBegun = last;
			const std::uint64_t first = options.fuzz.value_or(0), lastSeed = replayed ? first : options.fuzzLast;
			for (std::uint64_t played = first;; ++played) {
				state = begun;
				last = lastBegun;
				told = 0;
				script = replayed ? *replayed : apps::fuzz::generate(played, options.fuzzSteps);
				if (options.fuzzPlace) {
					const auto there = apps::fuzz::place(ways, ground, options.fuzzPlaceSeed.value_or(played));
					if (!there) {
						return fail("--fuzz-place: the level has no place to walk that has ground");
					}
					// A fall into nothing takes them back here, and not to where the mission began them.
					state.player.position = state.player.home = *there;
					std::printf("fuzz-place %.1f %.1f %.1f\n", static_cast<double>((*there)[0]), static_cast<double>((*there)[1]), static_cast<double>((*there)[2]));
				}
				watch.emplace(ground, box, story.teammate, &paintedWays);
				play();
				const std::uint64_t ticks = state.tick - begun.tick;
				// -1 when the mission has no teammate.
				const auto mate = std::ranges::find(state.people, story.teammate, &sim::Person::name);
				const double mateApart = story.teammate == 0 || mate == state.people.end() ? -1.0 : std::hypot(static_cast<double>(mate->position[0] - state.player.position[0]), static_cast<double>(mate->position[2] - state.player.position[2]));
				std::printf("fuzz %s: %zu anomalies in %llu steps, player at %.1f %.1f %.1f, health %.2f, teammate %.0f from them\n", replayed ? options.replay.c_str() : std::to_string(played).c_str(), told,
							static_cast<unsigned long long>(ticks), static_cast<double>(state.player.position[0]), static_cast<double>(state.player.position[1]), static_cast<double>(state.player.position[2]),
							static_cast<double>(state.player.health), mateApart);
				if (told > 0 && !replayed && !options.fuzzOut.empty()) {
					std::ofstream(options.fuzzOut + std::to_string(played) + ".input") << apps::fuzz::write(script);
				}
				std::fflush(stdout);
				if (played == lastSeed) {
					break;
				}
			}
		} else {
			play();
		}
		if (paged() && page != hud::Page::Playing) {
			paged()->show(page);
			for (int k = 0; k < 30; ++k) {
				look({});
			}
		}
		// A drop that came shows its armory.
		if (hud && state.called.supplying && armory) {
			hud->openDrop(*armory, {loadout, options.equity, options.influence, options.influenceWord, options.bought});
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
			const apps::Chase camera = cameraNow();
			const render::Matrix seen = camera.matrix();
			const auto own = ownNow();
			const auto shown = others(camera);
			phases.lap("people");
			scenery->update(*level, own, shown, sim::unseen(story, state), sim::turns(story, state), !otherwise() && !state.player.binoculars && state.player.scope == 0, seen, static_cast<float>(state.tick) * sim::rules::kStep);
			phases.lap("gather");
			if (effects) {
				scenery->add(effects->shown(camera.eye, camera.yaw, camera.pitch), looks);
			}
			phases.lap("effects");
			if (hud && showHud) {
				hud->see(seen);
				scenery->cover(*hud);
			}
			if (model && showHud) {
				model->see(seen);
				scenery->cover(*model);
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
		const apps::Chase camera = cameraNow();
		const render::Matrix seen = camera.matrix();
		scenery->update(*level, ownNow(), others(camera), sim::unseen(story, state), sim::turns(story, state), !otherwise() && !state.player.binoculars && state.player.scope == 0, seen, 0);
		if (effects) {
			scenery->add(effects->shown(camera.eye, camera.yaw, camera.pitch), looks);
		}
		if (const auto since = sim::failed(state)) {
			scenery->cover(apps::darken(*since));
		}
		if (state.fade.color != 0) {
			scenery->cover(apps::tint(state.fade.color, sim::shareOf(state.fade)));
		}
		if (hud && showHud) {
			hud->see(seen);
			scenery->cover(*hud);
		}
		if (model && showHud) {
			model->see(seen);
			scenery->cover(*model);
		}
		if (showControls) {
			platform::Layout usual(scheme);
			scenery->cover(apps::layOut(platform::ControlsPage(usual).lines(platform::Device::Keyboard)));
		} else if (options.showQuestion) {
			apps::Leaving question(true, whatIsLeft(given == nullptr));
			(void)question.press(false);
			scenery->cover(apps::layOut(question.lines()));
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
		std::printf("people %zu\n", state.people.size());
		// The teammate, and how high above the next thing under them.
		if (const auto mate = std::ranges::find(state.people, kTeammateName, &sim::Person::name); mate != state.people.end()) {
			const sim::Vector &m = mate->position;
			const auto below = ground.support(m[0], m[2], m[1] - 0.5f);
			std::printf("mate at %.2f %.2f %.2f, %.2f over what is below\n", static_cast<double>(m[0]), static_cast<double>(m[1]), static_cast<double>(m[2]), below ? static_cast<double>(m[1] - below->feet) : -1.0);
		}
		return out.flush() ? 0 : fail(picture + ": cannot write");
	}

	render::Phases *const measured = timed ? &phases : nullptr;
	std::unique_ptr<platform::Window> ours;
	if (given == nullptr) {
		auto opening = platform::Window::create("socom-me", {1440, 816}, fullscreen);
		if (!opening) {
			return fail(opening.error().message);
		}
		ours = std::move(*opening);
	}
	platform::Window *const window = given != nullptr ? given : ours.get();
	const auto kept = user::dataDirectory();
	const auto controlsFile = kept ? std::optional(*kept / "controls.conf") : std::nullopt;
	auto controls = platform::Controls::create(controlsFile ? platform::readLayout(*controlsFile, scheme) : platform::Layout(scheme));
	if (!controls) {
		return fail(std::string("no gamepads: ") + SDL_GetError());
	}
	const MouseRelease mouse(*controls);
	assist = controls->layout().assist;
	std::optional<render::Renderer> renderer;
	std::optional<apps::Scenery> scenery;
	const apps::HudRelease release(hud);
	const apps::Ftb1HudRelease releaseModel(model);
	const auto remake = [&]() -> std::expected<void, render::Error> {
		scenery.reset();
		if (hud) {
			hud->release();
		}
		if (model) {
			model->release();
		}
		auto made = render::Renderer::create(window->device(), settings);
		if (!made) {
			return std::unexpected(made.error());
		}
		renderer.emplace(std::move(*made));
		auto drawn = apps::Scenery::make(*renderer, *level, character.asset(), known(), looks);
		if (!drawn) {
			return std::unexpected(drawn.error());
		}
		scenery.emplace(std::move(*drawn));
		return hud ? hud->prepare(*renderer) : model ? model->prepare(*renderer) : std::expected<void, render::Error>{};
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
		assist = controls->layout().assist;
		if (controlsPage.takeChanged()) {
			const std::string problem = controlsFile ? platform::writeLayout(*controlsFile, controls->layout()) : "no directory: set XDG_DATA_HOME or HOME, or on Windows LOCALAPPDATA";
			if (!problem.empty()) {
				std::fprintf(stderr, "the controls are not kept: %s\n", problem.c_str());
			}
		}
	};
	apps::Leaving leaving(options.asks && frames < 0 && script.empty(), whatIsLeft(given == nullptr));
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
				return given != nullptr ? kClosed : 0;
			}
			if (helping) {
				if (controlsPage.handle(event) == platform::ControlsPage::Result::Closed) {
					closeControls();
				}
				continue;
			}
			if (leaving.open()) {
				if (leaving.handle(event, apps::clickedAt(event))) {
					return 0;
				}
				continue;
			}
			if (paged()) {
				pages.mouse(event, paged()->page(), mouseScale(event));
			}
			for (const platform::Action action : actions) {
				if (action == platform::Action::Help) {
					helping = hinted = true;
					controlsPage.show(controls->device());
					break;
				}
				pages.press(action);
				switch (action) {
				case platform::Action::Quit:
					switch (leaving.press(paged() && paged()->page() != hud::Page::Playing)) {
					case apps::Leaving::Quit::Closes: paged()->close(); break;
					case apps::Leaving::Quit::Asks: break;
					case apps::Leaving::Quit::Leaves: return 0;
					}
					break;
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
							flying.clear();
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
		apps::Paged *const onScreen = paged();
		const bool playing = !onScreen || onScreen->page() == hud::Page::Playing;
		wasPlaying = wasPlaying && playing && !helping && !leaving.open();
		controls->steady(state.player);
		controls->aim(playing);
		controls->capture(!helping && !leaving.open() && (playing || onScreen->page() == hud::Page::Team));
		if (helping || leaving.open()) {
			owed = 0;
		}
		if (onScreen && playing) {
			(void)pages.read(controls->layout(), controls->held());
			// A button whose page the HUD does not have is not taken.
			if (onScreen->offers(hud::Page::Pause) && pages.takePause()) {
				onScreen->show(hud::Page::Pause);
			} else if (onScreen->offers(hud::Page::Map) && pages.takeMap()) {
				onScreen->show(hud::Page::Map);
			} else if (onScreen->offers(hud::Page::Team) && pages.takeTeam() && !state.player.binoculars && state.player.gun.modeHeld < sim::rules::kModeHeld && state.player.health > 0 && story.teammate != 0) {
				onScreen->show(hud::Page::Team);
			}
		} else if (onScreen) {
			const bool mapButton = pages.takeMap(), pauseButton = pages.takePause(), teamButton = pages.takeTeam();
			if (onScreen->page() == hud::Page::Map ? mapButton : onScreen->page() == hud::Page::Team ? teamButton : pauseButton) {
				onScreen->close();
			}
		}
		for (; owed >= sim::rules::kStep; owed -= sim::rules::kStep) {
			wasPlaying = wasPlaying && (!paged() || paged()->page() == hud::Page::Playing);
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
				if (order == apps::HudView::Order::Deploy) {
					(void)sim::deploy(ground, arsenal, state, story.teammate, hud->deployed());
				} else if (order) {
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
			if (hud && hud->page() == hud::Page::Playing && state.called.supplying && armory) {
				// The drop's armory, over the mission until it is left, docs/re/ui-missions.md.
				if (!hud->dropOpen()) {
					hud->openDrop(*armory, {loadout, options.equity, options.influence, options.influenceWord, options.bought});
				}
				look(pages.read(controls->layout(), controls->held()));
				if (const auto dropped = hud->takeDropped()) {
					if (*dropped != loadout) {
						loadout = *dropped;
						library.setItems({loadout.items.begin(), loadout.items.end()});
						if (const auto arms = library.arms(*levelFile)) {
							arsenal = sim::arsenal(arms->characters, arms->firearms, sideFor(arms->characters), *rules);
							arsenal.falls = apps::falls(library);
							arsenal.mate = kTeammateName;
							sim::rearm(scatter, arsenal, state);
						}
					}
					sim::leaveDrop(state);
				}
				continue;
			}
			if (!paged() || paged()->page() == hud::Page::Playing) {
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
						flying.clear();
					}
					gather();
					again = true;
					hud->show(hud::Page::Playing);
				} else {
					hud->close();
				}
			}
			if (paged() && paged()->takeClosed()) {
				paged()->show(hud::Page::Playing);
			}
		}
		if (std::exchange(again, false)) {
			if (auto done = remake(); !done) {
				return fail(done.error().message);
			}
		}
		if (sim::over(state)) {
			std::printf("mission won\n");
			if (!result.empty()) {
				const apps::MissionResult back{sim::earned(state).value_or(0), std::min(state.called.strikes, apps::Campaign::kMostStrikes), sim::influenceEarned(state), std::min(state.called.drops, apps::Campaign::kMostDrops),
											   statistics(story, state)};
				if (const auto done = apps::writeResult(result, back); !done) {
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
		const apps::Chase camera = cameraNow();
		const render::Matrix seen = camera.matrix();
		const auto own = ownNow();
		const auto shown = others(camera);
		render::lap(measured, "people");
		scenery->update(*level, own, shown, sim::unseen(story, state), sim::turns(story, state), !otherwise() && !state.player.binoculars && state.player.scope == 0, seen, static_cast<float>(state.tick) * sim::rules::kStep);
		render::lap(measured, "gather");
		if (effects) {
			scenery->add(effects->shown(camera.eye, camera.yaw, camera.pitch), looks);
		}
		render::lap(measured, "effects");
		if (const auto since = sim::failed(state)) {
			scenery->cover(apps::darken(*since));
		}
		if (state.fade.color != 0) {
			scenery->cover(apps::tint(state.fade.color, sim::shareOf(state.fade)));
		}
		if (hud && showHud) {
			hud->see(seen);
			scenery->cover(*hud);
		}
		if (model && showHud) {
			model->see(seen);
			scenery->cover(*model);
		}
		if (helping) {
			scenery->cover(apps::layOut(controlsPage.lines()));
		} else if (leaving.open()) {
			scenery->cover(apps::layOut(leaving.lines()));
		} else if (overlay) {
			scenery->cover(apps::layOut(apps::describe(facts(window->device(), *renderer, camera, speed, rate))));
		} else if (!hinted && now - begun < kHint) {
			scenery->cover(apps::layOut({platform::hint(controls->layout(), controls->device())}));
		}
		render::lap(measured, "hud");
		if (auto done = window->present(*renderer, scenery->scene(seen, clear(), fog(), measured)); !done) {
			return fail(done.error().message);
		}
		phases.count();
		if (measured != nullptr && frame == 30) {
			phases.clear();  // the first pictures make what later ones have
		}
	}
	if (measured != nullptr) {
		std::printf("%s\n", window->device().name().c_str());
		phases.print();
	}
	return 0;
}

}  // namespace socom::apps
