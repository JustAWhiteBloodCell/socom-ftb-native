#pragma once

#include <expected>
#include <memory>
#include <string>

#include "assets/library.h"
#include "game/identify.h"

namespace socom::game {

// The library of a disc image, read as the profile of its ID says. A disc of no game that plays is an error.
[[nodiscard]] std::expected<std::unique_ptr<assets::Library>, Error> openLibrary(const std::string &image, cache::Store store);
// The same over a disc that is open already, whose ID is known.
[[nodiscard]] std::expected<std::unique_ptr<assets::Library>, Error> libraryOver(std::unique_ptr<vfs::Tree> tree, std::string_view discId, cache::Store store);

}  // namespace socom::game
