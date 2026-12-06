#pragma once

#include <array>
#include <expected>
#include <memory>
#include <string_view>

#include "assets/game.h"
#include "formats/level_nodes.h"
#include "formats/level_regions.h"
#include "formats/mesh_140.h"
#include "formats/mesh_180.h"
#include "game/identify.h"
#include "sim/combat_scatter.h"
#include "sim/rules.h"
#include "sim/tally.h"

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
	// How the player moves and looks; for a game whose numbers are not measured, an error that says so.
	[[nodiscard]] virtual std::expected<sim::Rules, Error> rules() const = 0;
	// How a mission is graded; the same for a game whose grading is not known.
	[[nodiscard]] virtual std::expected<const sim::Grading *, Error> grading() const = 0;
	// How its shots scatter: each game has its own model (docs/re/weapons.md, missions-ftb1.md).
	[[nodiscard]] virtual const sim::Scatter &scatter() const = 0;
	// The projection a mission is drawn with, across and up for one ahead (docs/re/gameplay-camera.md).
	[[nodiscard]] virtual std::array<float, 2> viewScale() const = 0;
};

// Fireteam Bravo 2's grades: those of sim/tally.h (docs/re/gameplay-stats.md).
class Ftb2Grading final : public sim::Grading {
public:
	[[nodiscard]] sim::Grades grade(const sim::Story &story, const sim::State &state) const override { return sim::gradesOf(story, state); }
};

class Ftb2 final : public Profile {
public:
	[[nodiscard]] Title title() const override { return Title::Ftb2; }
	[[nodiscard]] std::string_view name() const override { return "Fireteam Bravo 2"; }
	[[nodiscard]] const assets::Game &assets() const override { return assets_; }
	// The numbers of sim/rules.h, all measured on this game.
	[[nodiscard]] std::expected<sim::Rules, Error> rules() const override { return sim::rules::all(); }
	[[nodiscard]] std::expected<const sim::Grading *, Error> grading() const override { return &grading_; }
	// A cone that opens as the player moves and turns, and closes when steady.
	[[nodiscard]] const sim::Scatter &scatter() const override { return scatter_; }
	[[nodiscard]] std::array<float, 2> viewScale() const override { return {1.571f, 2.7724f}; }

private:
	Ftb2Grading grading_;
	sim::ConeScatter scatter_;
	assets::Game assets_{.files = {.missions = {"SP.ZDB", "SP1.ZDB", "SP2.ZDB"}, .dynamic = "DYNAMIC.ZDB", .common = "VCOMMON_", .global = "GLOBAL.ZDB"},
						 .readers = {.mesh = std::make_shared<const formats::Mesh140>(),
									  .level = std::make_shared<const formats::LevelRegions>(),
									  .commands = std::make_shared<const formats::CommandWords>(formats::ftb2Words()),
									  .mission = std::make_shared<const formats::MissionMsnd>(),
									  .characters = std::make_shared<const formats::Characters4d4>(),
									  .named = std::make_shared<const formats::NamedMsnv1bc>(),
									  .weapons = std::make_shared<const formats::Weapons190>(),
									  .sounds = std::make_shared<const formats::SoundListTable>()},
						  .cast = assets::Cast::First,
						  .regions = {.routes = true}};
};

// What is known of Fireteam Bravo 1 (docs/re/ftb1.md, levels.md, missions-ftb1.md). No disc of it plays yet: the launcher
// refuses its ID, and only tools and tests ask for this by title.
class Ftb1 final : public Profile {
public:
	Ftb1();
	[[nodiscard]] Title title() const override { return Title::Ftb1; }
	[[nodiscard]] std::string_view name() const override { return "Fireteam Bravo"; }
	[[nodiscard]] const assets::Game &assets() const override { return assets_; }
	// Measured in PPSSPP against Fireteam Bravo 2's by the same scripts (docs/re/gameplay-player.md).
	[[nodiscard]] std::expected<sim::Rules, Error> rules() const override;
	[[nodiscard]] std::expected<const sim::Grading *, Error> grading() const override;
	// A cone, and inside it each shot thrown off by the weapon's accuracy.
	[[nodiscard]] const sim::Scatter &scatter() const override { return scatter_; }
	// Wider than Fireteam Bravo 2's: 43.3 degrees high, 70.0 wide.
	[[nodiscard]] std::array<float, 2> viewScale() const override { return {1.4281f, 2.5202f}; }

private:
	assets::Game assets_;
	sim::AccuracyScatter scatter_;
};

[[nodiscard]] std::unique_ptr<const Profile> profileFor(Title title);
// The profile of a disc, by its ID; an ID of no game that plays is an error.
[[nodiscard]] std::expected<std::unique_ptr<const Profile>, Error> profileFor(std::string_view discId);

}  // namespace socom::game
