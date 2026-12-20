#pragma once

#include <array>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "assets/library.h"
#include "hud/hud.h"
#include "overrides/open.h"
#include "platform/bindings.h"
#include "platform/window.h"
#include "render/types.h"
#include "sim/ai.h"
#include "sim/simulation.h"
#include "sounds.h"

namespace socom::apps {

// How a mission is run, as socom_play's options have it.
struct MissionOptions {
	long frames = -1;  // pictures until it ends; -1: no limit
	long bench = 0;    // pictures to measure without a window
	bool timed = false;
	bool overlay = false;
	bool showHud = true;
	bool wantSound = true;
	bool fullscreen = false;
	bool showControls = false;
	bool showQuestion = false;  // in the picture, as showControls
	bool asks = true;  // before the player's key to quit ends it, unless the run is made up
	Sounds::Volumes volumes = Sounds::kUsual;
	hud::Page page = hud::Page::Playing;
	platform::Scheme scheme = platform::Scheme::Modern;
	sim::Assist assist = sim::Assist::Game;  // of a run with a script; one that is played has the player's, of the controls
	std::vector<std::pair<int, sim::Input>> script;  // what is done before a picture
	// Orders to the teammate, each given before the part of the script of that number, as the team menu gives them.
	std::vector<std::pair<std::size_t, sim::Order>> orders;
	// QA: play so many steps of seeded input in place of the script for each seed from fuzz to fuzzLast, each from the state the mission
	// began with, and say what goes wrong (apps/fuzz.h). One load serves them all, as loading costs more than a run.
	std::optional<std::uint64_t> fuzz;
	std::uint64_t fuzzLast = 0;
	bool fuzzPlace = false;  // QA: start each run at a place chosen by its seed from where the level can be walked, not at the mission's start
	std::optional<std::uint64_t> fuzzPlaceSeed;  // the seed for that place, if not the run's: as --replay has none
	int fuzzSteps = 3600;
	std::string fuzzOut;  // the start of a file name, for the input of each seed that found something: fuzzOut SEED .input, to replay it with --replay
	std::string replay;   // a file of input, as fuzzOut writes it, for the script
	std::string image;
	std::string levelText;  // any part of the path of a file with a level
	std::string picture;    // a file: one picture without a window
	std::string personText;
	std::string result;     // a file: what a won mission hands back
	std::size_t personMesh = 0;
	std::optional<std::array<float, 4>> at;
	std::optional<std::array<float, 3>> mateAt;  // where the teammate is put, as a harness writes it, to compare with the game
	std::optional<std::uint64_t> seed = 1;
	std::vector<std::uint32_t> items;  // that the player takes, by names; none: what the mission gives
	std::uint32_t sidekick = assets::Library::kSidekick;  // the teammate, as the team screen chose by gv_Sidekick
	std::uint8_t strikes = 1;  // that can be called at most
	std::uint8_t drops = 1;    // supply drops, the same
	// What a supply drop's armory shows and offers: the player's command equity, influence and its word, and what was bought.
	std::uint32_t equity = 0;
	std::int32_t influence = 0;
	std::string influenceWord;
	std::set<std::uint32_t> bought;
	bool dynamic = false;  // one that is made up by the seed, in place of the story's
	render::Settings settings = render::Settings::enhanced();
	overrides::Choice files;
};

// Plays a mission until it ends: what socom_play ends with. What goes wrong is told. given: the window it is in; without one it makes its own.
[[nodiscard]] int runMission(MissionOptions options, platform::Window *given = nullptr);

}  // namespace socom::apps
