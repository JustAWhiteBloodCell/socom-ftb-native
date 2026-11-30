// Walks about in a level. Fireteam Bravo 2 only.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>

#include "character.h"
#include "chase.h"
#include "crowd.h"
#include "drawable.h"
#include "effects.h"
#include "campaign.h"
#include "hud_input.h"
#include "hud_view.h"
#include "overlay.h"
#include "overrides/open.h"
#include "platform/controls.h"
#include "platform/window.h"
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
	"usage: socom_play IMAGE LEVEL [--at X Y Z DEGREES] [--character FILE MESH] [--people SEED|none] [--mode accurate|enhanced] [--controls modern|legacy] [--overlay] [--no-hud] [--page map|pause|team|controls] [--frames N] [--do STEPS,X,Y,BUTTONS[,RIGHT,UP]]... [--picture OUT.ppm] [--overrides DIR] [--no-overrides] [--strict-overrides]\n"
	"  LEVEL is any part of the path of a file with a level, FILE of one with characters. Without --character it is the mission's player,\n"
	"  and without --at they stand where the mission starts, or somewhere if that is not known.\n"
	"  Who else is there is chosen by SEED, a number; 1 without --people.\n"
	"  --controls: modern, as it is without, goes with W A S D or the left stick and looks with the mouse or the right one. legacy is as on a PSP.\n"
	"  F2, or the right stick pressed, shows all keys and buttons of the scheme and the device in use. Escape quits.\n"
	"  A tap of the button to act restrains, plants a charge or picks up what is in front of the player; held, it reloads. The one for the mode, held, opens the wheel.\n"
	"  --overlay starts with the details on, --no-hud is without the HUD, --page map|pause|team|controls shows one in the picture.\n"
	"  Files of the player's are taken in place of the disc's, see docs/design/overrides.md. --overrides looks for them in DIR, --no-overrides plays the disc alone,\n"
	"  and --strict-overrides ends if a set of them is refused.\n"
	"  It ends with 10 when the mission is won, and with 11 when it is lost.\n"
	"  --picture draws one picture without a window, after what --do says: so many steps of 1/60 s with the stick at X and Y, -1 to 1,\n"
	"  up and right being positive, and buttons of L (aside), R (lock), T (stance), D (look around), X (fire), S (reload), O (circle) and F (mode of firing, or longer, the wheel), or - for none.\n"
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
	std::array<char, 10> buttons{};
	const int found = std::sscanf(text, "%d,%f,%f,%9[LRTDXSFO-],%f,%f", &count, &x, &y, buttons.data(), &right, &up);
	if ((found != 4 && found != 6) || !(std::abs(right) <= 300) || !(std::abs(up) <= 300) || count < 0 || !(std::abs(x) <= 1) || !(std::abs(y) <= 1)) {
		return std::nullopt;
	}
	const auto byte = [](float value) { return static_cast<std::uint8_t>(std::clamp(128 + std::lround(value * 127.5f), 0l, 255l)); };
	const auto has = [&](char button) { return std::string_view(buttons.data()).contains(button); };
	return std::pair{count, sim::Input{byte(x), byte(-y), has('L'), has('R'), has('T'), has('D'), has('X'), has('S'), has('F'), has('O'),
									   found == 6, static_cast<std::int16_t>(std::lround(right * 100)), static_cast<std::int16_t>(std::lround(up * 100))}};
}

// Other things that are drawn as people are: keys among the types.
constexpr std::uint32_t kArmedOtherwise = 0xFFFFFFFE;
constexpr std::array<std::uint32_t, 2> kGrenades{0xFFFFFFF0, 0xFFFFFFF1};
using Things = std::map<std::uint32_t, const assets::Asset *>;

// The level, the character and the other people together, in the renderer's terms.
struct Scenery {
	apps::Drawable level, character;
	apps::Drawable effects;  // only textures
	std::map<std::uint32_t, apps::Drawable> people;  // by type
	std::vector<render::Vertex> vertices;
	std::vector<std::uint32_t> indices;
	std::vector<render::Batch> batches;
	std::set<std::uint32_t> turned;  // vertices that are not where the level has them

	static std::expected<Scenery, render::Error> make(render::Renderer &renderer, const assets::Asset &level, const assets::Asset &person, const apps::Crowd &crowd, const Things &things, const assets::Asset &effects) {
		auto first = apps::Drawable::make(renderer, level);
		auto second = apps::Drawable::make(renderer, person);
		auto third = apps::Drawable::make(renderer, effects);
		if (!first || !second || !third) {
			return std::unexpected(!first ? first.error() : !second ? second.error() : third.error());
		}
		Scenery out{std::move(*first), std::move(*second), std::move(*third), {}, {}, {}, {}, {}};
		for (const auto &[type, other] : crowd.types()) {
			auto made = apps::Drawable::make(renderer, other.asset());
			if (!made) {
				return std::unexpected(made.error());
			}
			out.people.emplace(type, std::move(*made));
		}
		for (const auto &[key, thing] : things) {
			auto made = apps::Drawable::make(renderer, *thing);
			if (!made) {
				return std::unexpected(made.error());
			}
			out.people.emplace(key, std::move(*made));
		}
		out.vertices = out.level.vertices;
		out.vertices.insert(out.vertices.end(), out.character.vertices.begin(), out.character.vertices.end());
		out.indices = level.model.indices;
		const auto offset = static_cast<std::uint32_t>(out.level.vertices.size());
		for (const std::uint32_t index : person.model.indices) {
			out.indices.push_back(index + offset);
		}
		return out;
	}

	void update(const assets::Asset &asset, const convert::Model &person, std::span<const apps::Crowd::Shown> others, const std::set<std::uint32_t> &gone, const std::vector<sim::Ground::Turn> &turns, bool shown, const render::Matrix &seen, float seconds) {
		level.sort(asset, apps::eyeOf(seen));
		level.scroll(asset, seconds);
		for (std::size_t i = 0; i < person.vertices.size() && level.vertices.size() + i < vertices.size(); ++i) {
			vertices[level.vertices.size() + i] = {person.vertices[i].position, person.vertices[i].color, person.vertices[i].uv};
		}
		for (const std::uint32_t vertex : turned) {
			vertices[vertex] = level.vertices[vertex];
		}
		turned.clear();
		for (const sim::Ground::Turn &turn : turns) {
			for (const convert::Model::Batch &batch : asset.model.batches) {
				if (batch.below == turn.node) {
					const auto of = std::span(asset.model.indices).subspan(batch.first, batch.count);
					turned.insert(of.begin(), of.end());
				}
			}
		}
		// Each is of one node: what is placed has its own vertices.
		for (const sim::Ground::Turn &turn : turns) {
			for (const convert::Model::Batch &batch : asset.model.batches) {
				for (const std::uint32_t vertex : batch.below == turn.node ? std::span(asset.model.indices).subspan(batch.first, batch.count) : std::span<const std::uint32_t>{}) {
					vertices[vertex].position = sim::Ground::turned(turn, level.vertices[vertex].position);
				}
			}
		}
		// Before what is drawn at the end of a frame.
		batches.clear();
		const auto add = [&](std::size_t from, std::size_t to) {
			for (std::size_t i = from; i < to; ++i) {
				if (!gone.contains(asset.model.batches[level.source[i]].below)) {
					batches.push_back(level.batches[i]);
				}
			}
		};
		add(0, level.late);
		for (render::Batch batch : shown ? character.batches : std::vector<render::Batch>{}) {
			batch.first += static_cast<std::uint32_t>(asset.model.indices.size());
			batches.push_back(batch);
		}
		// Without the overlay and the others of the picture before.
		vertices.resize(level.vertices.size() + character.vertices.size());
		indices.resize(asset.model.indices.size() + person.indices.size());
		for (const apps::Crowd::Shown &other : others) {
			const auto found = people.find(other.type);
			if (found == people.end()) {
				continue;
			}
			const auto base = static_cast<std::uint32_t>(vertices.size()), first = static_cast<std::uint32_t>(indices.size());
			for (const convert::Model::Vertex &v : other.model.vertices) {
				vertices.push_back({v.position, v.color, v.uv});
			}
			for (const std::uint32_t index : other.model.indices) {
				indices.push_back(base + index);
			}
			for (render::Batch batch : found->second.batches) {
				batch.first += first;
				batches.push_back(batch);
			}
		}
		add(level.late, level.batches.size());
	}

	// After what update drew.
	void add(const apps::Effects::Shown &shown, const assets::Asset &asset) {
		const auto base = static_cast<std::uint32_t>(vertices.size()), first = static_cast<std::uint32_t>(indices.size());
		vertices.insert(vertices.end(), shown.vertices.begin(), shown.vertices.end());
		for (const std::uint32_t index : shown.indices) {
			indices.push_back(base + index);
		}
		for (const auto &run : shown.runs) {
			const auto texture = effects.textures.find(run.texture);
			if (texture == effects.textures.end()) {
				continue;
			}
			render::Material material{};
			material.texture = &texture->second;
			material.blend = apps::blendOf(asset.textures.at(run.texture).blend);
			material.writeDepth = false;
			material.fogged = material.blend == render::Blend::Mix;
			material.discardClear = true;
			batches.push_back({first + run.first, run.count, material});
		}
	}

	void cover(apps::HudView &hud) { hud.draw(vertices, indices, batches); }

	// Over everything that update drew.
	void cover(const apps::Flat &flat) {
		const auto base = static_cast<std::uint32_t>(vertices.size()), first = static_cast<std::uint32_t>(indices.size());
		vertices.insert(vertices.end(), flat.vertices.begin(), flat.vertices.end());
		for (const std::uint32_t index : flat.indices) {
			indices.push_back(base + index);
		}
		render::Material material{};
		material.blend = render::Blend::Mix;
		material.writeDepth = false;
		material.flat = true;
		batches.push_back({first, static_cast<std::uint32_t>(flat.indices.size()), material});
	}
};

}  // namespace

int main(int argc, char **argv) {
	long frames = -1;
	bool overlay = false, showHud = true, fullscreen = false, showControls = false;
	auto page = hud::Page::Playing;
	auto scheme = platform::Scheme::Modern;
	std::vector<std::pair<int, sim::Input>> script;
	std::string image, levelText, picture, personText;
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
		} else if (arg == "--fullscreen") {
			fullscreen = true;
		} else if (arg == "--overlay") {
			overlay = true;
		} else if (arg == "--frames" && i + 1 < argc) {
			frames = std::strtol(argv[++i], nullptr, 10);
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
	Things things;
	for (const auto &[key, asset] : carried) {
		things.emplace(key, &asset);
	}
	if (armed) {
		things.emplace(kArmedOtherwise, &armed->asset());
	}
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
		const auto told = objectives();
		if (const auto done = hud->step(state, {&arsenal, &story, mate == state.people.end() ? nullptr : &*mate, told, buttons, inverted}); !done) {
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
			if (shot.who != sim::kNobody) {
				continue;
			}
			// A little further than it went, to meet what stopped it.
			const sim::Vector way{shot.to[0] - shot.from[0], shot.to[1] - shot.from[1], shot.to[2] - shot.from[2]};
			const float length = std::hypot(way[0], way[1], way[2]);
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
		sim::step(story, state, skipped, &ground);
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
	};
	const auto fog = [&] {
		const formats::Fog f = level->fog.value_or(formats::Fog{});
		return render::Fog{f.color, f.start, f.end};
	};
	// As far as the level is seen.
	const auto others = [&](const apps::Chase &camera) {
		auto out = crowd.near(state.people, camera.eye, state.player.yaw, level->fog ? level->fog->end : 2000);
		if (otherwise()) {
			out.push_back({kArmedOtherwise, armed->model(state.player)});
		}
		for (const sim::Thrown &one : state.thrown) {
			const auto thing = one.sort < kGrenades.size() ? things.find(kGrenades[one.sort]) : things.end();
			if (thing != things.end()) {
				apps::Crowd::Shown shown{thing->first, thing->second->model};
				for (convert::Model::Vertex &vertex : shown.model.vertices) {
					for (std::size_t axis = 0; axis < 3; ++axis) {
						vertex.position[axis] += one.position[axis];
					}
				}
				out.push_back(std::move(shown));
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

	if (!picture.empty()) {
		auto device = render::Device::create({});
		if (!device) {
			return fail(device.error().message);
		}
		auto renderer = render::Renderer::create(**device, settings);
		auto scenery = renderer ? Scenery::make(*renderer, *level, character.asset(), crowd, things, looks) : std::unexpected(renderer.error());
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
		const apps::Chase camera = apps::Chase::behind(ground, state.player, height);
		const render::Matrix seen = camera.matrix();
		scenery->update(*level, character.model(state.player), others(camera), sim::unseen(story, state), sim::turns(story, state), !otherwise(), seen, 0);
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
			scenery->cover(apps::layOut(platform::help(scheme, platform::Device::Keyboard)));
		} else if (overlay) {
			scenery->cover(apps::layOut(apps::describe(facts(**device, *renderer, camera, 1, std::nullopt))));
		}
		const auto drawn = renderer->render({scenery->vertices, scenery->indices, seen, clear(), scenery->batches, fog()});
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

	auto window = platform::Window::create("socom-me", {1440, 816}, fullscreen);
	if (!window) {
		return fail(window.error().message);
	}
	auto controls = platform::Controls::create(scheme);
	if (!controls) {
		return fail(std::string("no gamepads: ") + SDL_GetError());
	}
	std::optional<render::Renderer> renderer;
	std::optional<Scenery> scenery;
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
		auto drawn = Scenery::make(*renderer, *level, character.asset(), crowd, things, looks);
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
	advance({});
	float speed = 1, owed = 0;
	// The controls, which the game waits for, and for a while how to see them.
	bool helping = false, hinted = false;
	constexpr std::uint64_t kHint = 8'000'000'000;
	apps::HudInput pages;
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
			controls->handle(event);
			if (event.type == SDL_EVENT_QUIT) {
				return 0;
			}
			for (const platform::Action action : platform::actionsOf(scheme, event)) {
				if (action == platform::Action::Help || (helping && action == platform::Action::Quit)) {
					helping = !helping;
					hinted = true;
					continue;
				}
				if (!helping) {
					pages.press(action);
				}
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
					break;
				}
				case platform::Action::Load: {
					std::ifstream in(saved, std::ios::binary);
					const std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
					const auto loaded = sim::load(std::as_bytes(std::span(text)), origin);
					const bool whole = loaded && sim::fits(story, *loaded);
					if (whole) {
						state = *loaded;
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
		controls->capture(!helping && (!hud || hud->page() == hud::Page::Playing || hud->page() == hud::Page::Team));
		if (helping) {
			owed = 0;
		}
		if (hud && hud->page() == hud::Page::Playing) {
			(void)pages.read(controls->held());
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
				hud->show(hud::Page::Playing);
			}
		}
		for (; owed >= sim::rules::kStep; owed -= sim::rules::kStep) {
			// The team menu takes the buttons, and the mission goes on. It waits while another page is there.
			if (hud && hud->page() == hud::Page::Team) {
				const sim::Input all = controls->read();
				sim::Input input;
				input.stickX = all.stickX;
				input.stickY = all.stickY;
				input.twoSticks = all.twoSticks;
				input.lookX = all.lookX;
				input.lookY = all.lookY;
				menu = pages.read(controls->held());
				advance(input);
				menu = {};
				const auto order = hud ? hud->takeOrder() : std::nullopt;
				if (order) {
					sim::tell(ground, state, story.teammate, static_cast<sim::Order>(*order));
				}
				if (hud && (order || hud->takeClosed() || state.player.health <= 0)) {
					hud->show(hud::Page::Playing);
				}
				continue;
			}
			if (!hud || hud->page() == hud::Page::Playing) {
				advance(controls->read());
				continue;
			}
			look(pages.read(controls->held()));
			const auto choice = hud ? hud->takeChoice() : std::nullopt;
			if (choice == apps::HudView::Choice::Abort) {
				return 0;
			}
			if (choice == apps::HudView::Choice::Invert) {
				inverted = !inverted;
			} else if (choice) {
				if (choice == apps::HudView::Choice::Restart) {
					state = beginning;
					if (effects) {
						effects->clear();
					}
					gather();
					again = true;
				}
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
			return apps::kWon;
		}
		if (sim::lost(state)) {
			std::printf("mission lost\n");
			return apps::kLost;
		}
		++pictures;
		if (now - counted >= kCount) {
			rate = static_cast<float>(pictures) * 1e9f / static_cast<float>(now - counted);
			pictures = 0;
			counted = now;
		}
		const apps::Chase camera = apps::Chase::behind(ground, state.player, height);
		const render::Matrix seen = camera.matrix();
		scenery->update(*level, character.model(state.player), others(camera), sim::unseen(story, state), sim::turns(story, state), !otherwise(), seen, static_cast<float>(state.tick) * sim::rules::kStep);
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
		if (helping) {
			scenery->cover(apps::layOut(platform::help(scheme, controls->device())));
		} else if (overlay) {
			scenery->cover(apps::layOut(apps::describe(facts((*window)->device(), *renderer, camera, speed, rate))));
		} else if (!hinted && now - begun < kHint) {
			scenery->cover(apps::layOut({platform::hint(scheme, controls->device())}));
		}
		if (auto done = (*window)->present(*renderer, {scenery->vertices, scenery->indices, seen, clear(), scenery->batches, fog()}); !done) {
			return fail(done.error().message);
		}
	}
	return 0;
}
