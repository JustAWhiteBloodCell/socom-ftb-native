#pragma once

#include <cstdint>
#include <expected>
#include <filesystem>
#include <map>
#include <memory>
#include <optional>
#include <string>

#include "game/profile.h"
#include "menu.h"
#include "overrides/open.h"
#include "platform/bindings.h"
#include "render/types.h"

// A game's front end: what the player sees from the title to a mission, and the missions it starts. socom_menu opens
// the disc and asks the profile's game for its own (docs/design/games.md). It is in apps because game sits below them.
namespace socom::apps {

// socom_menu's command line, the same for every game. What a movie's name means is the front end's.
struct MenuOptions {
	std::string image, movie, picture;  // no movie: the front end's first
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
	std::map<std::uint32_t, MenuProgram::Over> overs;  // at which steps the mission that is chosen ends, without being played
	std::optional<std::filesystem::path> result;  // what they hand back when won
	// Fireteam Bravo 1's kept profile, in place of the data directory's, read and written also with made-up presses.
	std::optional<std::filesystem::path> profile;
	render::Settings settings = render::Settings::enhanced();
};

class Frontend {
public:
	virtual ~Frontend() = default;
	// Plays the disc until the player quits. What the program ends with: 0, or 1 after telling what went wrong.
	[[nodiscard]] virtual int run(const MenuOptions &options, overrides::Opened opened) const = 0;
};

// The front end of the profile's game.
[[nodiscard]] std::unique_ptr<const Frontend> frontendFor(const game::Profile &profile);

}  // namespace socom::apps
