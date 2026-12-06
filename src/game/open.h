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
// For what only looks at a disc, such as the viewer: the same for a game that is known but does not play yet.
[[nodiscard]] std::expected<std::unique_ptr<assets::Library>, Error> lookAt(const std::string &image, cache::Store store);
[[nodiscard]] std::expected<std::unique_ptr<assets::Library>, Error> lookOver(std::unique_ptr<vfs::Tree> tree, std::string_view discId, cache::Store store);

}  // namespace socom::game
