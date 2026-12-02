#pragma once

#include <array>
#include <map>
#include <string>
#include <vector>

#include "cache/store.h"
#include "convert/texture.h"
#include "formats/characters.h"
#include "formats/map_lines.h"
#include "formats/mission.h"
#include "formats/mission_list.h"
#include "formats/movie.h"
#include "formats/program.h"
#include "formats/sound_bank.h"
#include "formats/sound_list.h"
#include "formats/texts.h"
#include "formats/weapon.h"
#include "formats/zdb.h"

namespace socom::assets {

using disc::Error;
using disc::ErrorCode;

// A library of menus or of the HUD, ready to draw.
struct Screens {
	struct Texture {
		convert::Picture picture;
		std::array<bool, 2> clamped{};
		std::uint32_t hash = 0;
	};
	formats::MovieLibrary library;
	std::vector<Texture> textures;  // as the library numbers them
};

// What someone of a team takes into a mission, as hashes of names. 0 is nothing.
struct Loadout {
	static constexpr std::size_t kThings = 5;  // primary and secondary weapon, and three pieces of equipment
	std::array<std::uint32_t, kThings + 3> items{};  // after them attachments: two of the primary, one of the secondary
	bool operator==(const Loadout &) const = default;
};
// The player and the three that can be with them, as a mission's files have them. docs/re/ui-missions.md
using Team = std::array<Loadout, 4>;

// The first FSHl entry of a file of the disc. Any case of letters.
[[nodiscard]] std::expected<Screens, Error> loadScreens(vfs::Tree &tree, cache::Store &store, const std::string &file);

// Its movies alone.
[[nodiscard]] std::expected<formats::MovieLibrary, Error> loadMovies(vfs::Tree &tree, const std::string &file);

// The scripts of the first ZANM entry of a file.
[[nodiscard]] std::expected<formats::Program, Error> loadProgram(vfs::Tree &tree, const std::string &file);

// What the campaign's map tells of the missions of the story.
[[nodiscard]] std::expected<std::vector<formats::MissionCard>, Error> loadMissions(vfs::Tree &tree);

// The directory of the disc that has a mission of the story, with / at its end.
[[nodiscard]] std::expected<std::string, Error> findMission(vfs::Tree &tree, std::uint32_t mission);

// A variable of scripts that is always there, and what it starts with.
struct Variable {
	std::uint32_t name = 0;  // its hash
	std::uint32_t value = 0;
	bool kept = false;  // with the profile
	bool operator==(const Variable &) const = default;
};
[[nodiscard]] std::expected<std::vector<Variable>, Error> loadVariables(vfs::Tree &tree);

// The teams of the story's missions, by the hash of the mission's name.
[[nodiscard]] std::expected<std::map<std::uint32_t, Team>, Error> loadTeams(vfs::Tree &tree);

// What a place offers once its mission is won: all that a mission made up there can have, its DYNAMIC.ZDB beside the story's, and what is
// told of its objectives. docs/re/ui-missions.md
struct Offer {
	formats::Mission all;
	std::vector<formats::ObjectiveText> told;  // by the objectives' numbers
};
// By the missions of the story, of those places that have one.
[[nodiscard]] std::expected<std::map<std::uint32_t, Offer>, Error> loadOffers(vfs::Tree &tree);

// All that can be carried: what it is and costs, and which attachments go where.
struct Armory {
	formats::Firearms firearms;
	formats::Weapons weapons;
};
[[nodiscard]] std::expected<Armory, Error> loadArmory(vfs::Tree &tree);

// A texture of a mission of the story, by its hash, from the files for one player in its directory.
[[nodiscard]] std::expected<Screens::Texture, Error> loadPicture(vfs::Tree &tree, cache::Store &store, const std::string &directory, std::uint32_t hash);

// The disc's first table of texts.
[[nodiscard]] std::expected<formats::Texts, Error> loadTexts(vfs::Tree &tree);

// All sounds by their names, and the files of streams.
[[nodiscard]] std::expected<formats::SoundList, Error> loadSoundList(vfs::Tree &tree);

// A bank of sounds by its name, as UI.
[[nodiscard]] std::expected<formats::SoundBank, Error> loadSoundBank(vfs::Tree &tree, std::string_view name);

}  // namespace socom::assets
