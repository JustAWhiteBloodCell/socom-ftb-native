#pragma once

#include <expected>
#include <memory>
#include <string_view>

#include "assets/game.h"
#include "formats/level_nodes.h"
#include "formats/level_regions.h"
#include "formats/mesh_140.h"
#include "formats/mesh_180.h"
#include "game/identify.h"

// What differs between games, behind one class for each (docs/design/games.md). A profile is made when a disc is
// opened, belongs to whoever opened it, and does not change. Modules below apps never see it: each is handed
// its own part.
namespace socom::game {

class Profile {
public:
	virtual ~Profile() = default;
	[[nodiscard]] virtual Title title() const = 0;
	[[nodiscard]] virtual std::string_view name() const = 0;  // for messages
	// What the library needs of the game: where things are on its disc.
	[[nodiscard]] virtual const assets::Game &assets() const = 0;
};

class Ftb2 final : public Profile {
public:
	[[nodiscard]] Title title() const override { return Title::Ftb2; }
	[[nodiscard]] std::string_view name() const override { return "Fireteam Bravo 2"; }
	[[nodiscard]] const assets::Game &assets() const override { return assets_; }

private:
	assets::Game assets_{.files = {.missions = {"SP.ZDB", "SP1.ZDB", "SP2.ZDB"}, .dynamic = "DYNAMIC.ZDB", .common = "VCOMMON_", .global = "GLOBAL.ZDB"},
						 .readers = {.mesh = std::make_shared<const formats::Mesh140>(),
									  .level = std::make_shared<const formats::LevelRegions>(),
									  .commands = std::make_shared<const formats::CommandWords>(formats::ftb2Words()),
									  .mission = std::make_shared<const formats::MissionMsnd>(),
									  .characters = std::make_shared<const formats::Characters4d4>(),
									  .named = std::make_shared<const formats::NamedMsnv1bc>()}};
};

// What is known of Fireteam Bravo 1 (docs/re/ftb1.md, levels.md, missions-ftb1.md). No disc of it plays yet: the launcher
// refuses its ID, and only tools and tests ask for this by title.
class Ftb1 final : public Profile {
public:
	Ftb1();
	[[nodiscard]] Title title() const override { return Title::Ftb1; }
	[[nodiscard]] std::string_view name() const override { return "Fireteam Bravo"; }
	[[nodiscard]] const assets::Game &assets() const override { return assets_; }

private:
	assets::Game assets_;
};

[[nodiscard]] std::unique_ptr<const Profile> profileFor(Title title);
// The profile of a disc, by its ID; an ID of no game that plays is an error.
[[nodiscard]] std::expected<std::unique_ptr<const Profile>, Error> profileFor(std::string_view discId);

}  // namespace socom::game
