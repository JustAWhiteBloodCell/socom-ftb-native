#pragma once

#include <string>
#include <vector>

#include "cache/store.h"
#include "convert/texture.h"
#include "formats/mission_list.h"
#include "formats/movie.h"
#include "formats/program.h"
#include "formats/texts.h"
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

// The first FSHl entry of a file of the disc. Any case of letters.
[[nodiscard]] std::expected<Screens, Error> loadScreens(vfs::IsoTree &tree, cache::Store &store, const std::string &file);

// Its movies alone.
[[nodiscard]] std::expected<formats::MovieLibrary, Error> loadMovies(vfs::IsoTree &tree, const std::string &file);

// The scripts of the first ZANM entry of a file.
[[nodiscard]] std::expected<formats::Program, Error> loadProgram(vfs::IsoTree &tree, const std::string &file);

// What the campaign's map tells of the missions of the story.
[[nodiscard]] std::expected<std::vector<formats::MissionCard>, Error> loadMissions(vfs::IsoTree &tree);

// The directory of the disc that has a mission of the story, with / at its end.
[[nodiscard]] std::expected<std::string, Error> findMission(vfs::IsoTree &tree, std::uint32_t mission);

// A texture of a mission of the story, by its hash, from the files for one player in its directory.
[[nodiscard]] std::expected<Screens::Texture, Error> loadPicture(vfs::IsoTree &tree, cache::Store &store, const std::string &directory, std::uint32_t hash);

// The disc's first table of texts.
[[nodiscard]] std::expected<formats::Texts, Error> loadTexts(vfs::IsoTree &tree);

}  // namespace socom::assets
