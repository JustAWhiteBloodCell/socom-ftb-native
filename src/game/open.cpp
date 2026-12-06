#include "game/open.h"

#include "disc/disc.h"
#include "game/profile.h"
#include "vfs/iso9660.h"

namespace socom::game {

std::expected<std::unique_ptr<assets::Library>, Error> openLibrary(const std::string &image, cache::Store store) {
	auto disc = disc::openDisc(image);
	auto tree = disc ? vfs::IsoTree::open(std::move(*disc)) : std::unexpected(disc.error());
	if (!tree) {
		return std::unexpected(tree.error());
	}
	auto owned = std::make_unique<vfs::IsoTree>(std::move(*tree));
	const auto id = vfs::discId(*owned);
	if (!id) {
		return std::unexpected(id.error());
	}
	return libraryOver(std::move(owned), *id, std::move(store));
}

std::expected<std::unique_ptr<assets::Library>, Error> libraryOver(std::unique_ptr<vfs::Tree> tree, std::string_view discId, cache::Store store) {
	const auto profile = profileFor(discId);
	if (!profile) {
		return std::unexpected(Error{profile.error().code, std::string(discId) + " is " + profile.error().message});
	}
	return assets::Library::over(std::move(tree), std::move(store), (*profile)->assets());
}

}  // namespace socom::game
