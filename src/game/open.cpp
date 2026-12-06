#include "game/open.h"

#include "disc/disc.h"
#include "game/profile.h"
#include "vfs/iso9660.h"

namespace socom::game {

namespace {

using Lookup = std::expected<Title, Error> (*)(std::string_view);

std::expected<std::unique_ptr<assets::Library>, Error> over(std::unique_ptr<vfs::Tree> tree, std::string_view discId, cache::Store store, Lookup lookup) {
	const auto title = lookup(discId);
	if (!title) {
		return std::unexpected(Error{title.error().code, std::string(discId) + " is " + title.error().message});
	}
	return assets::Library::over(std::move(tree), std::move(store), profileFor(*title)->assets());
}

std::expected<std::unique_ptr<assets::Library>, Error> open(const std::string &image, cache::Store store, Lookup lookup) {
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
	return over(std::move(owned), *id, std::move(store), lookup);
}

}  // namespace

std::expected<std::unique_ptr<assets::Library>, Error> openLibrary(const std::string &image, cache::Store store) { return open(image, std::move(store), identify); }

std::expected<std::unique_ptr<assets::Library>, Error> libraryOver(std::unique_ptr<vfs::Tree> tree, std::string_view discId, cache::Store store) {
	return over(std::move(tree), discId, std::move(store), identify);
}

std::expected<std::unique_ptr<assets::Library>, Error> lookAt(const std::string &image, cache::Store store) { return open(image, std::move(store), known); }

std::expected<std::unique_ptr<assets::Library>, Error> lookOver(std::unique_ptr<vfs::Tree> tree, std::string_view discId, cache::Store store) {
	return over(std::move(tree), discId, std::move(store), known);
}

}  // namespace socom::game
