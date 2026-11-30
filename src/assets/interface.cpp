#include "assets/interface.h"

namespace socom::assets {

namespace {

std::expected<std::vector<std::byte>, Error> firstOf(vfs::IsoTree &tree, const vfs::Entry &file, std::string_view type) {
	formats::FileSource source(tree, file);
	const auto zdb = formats::Zdb::open(source);
	if (!zdb) {
		return std::unexpected(zdb.error());
	}
	for (const formats::ZdbEntry &entry : zdb->entries()) {
		if (entry.typeName() == type) {
			return zdb->load(entry);
		}
	}
	return std::unexpected(Error{ErrorCode::OutOfRange, file.path + ": no " + std::string(type) + " entry"});
}

std::expected<std::vector<std::byte>, Error> entryOf(vfs::IsoTree &tree, const std::string &file, std::string_view type) {
	const vfs::Entry *found = tree.find(file);
	if (found == nullptr || found->directory) {
		return std::unexpected(Error{ErrorCode::OutOfRange, file + ": no such file on the disc"});
	}
	return firstOf(tree, *found, type);
}

}  // namespace

std::expected<formats::MovieLibrary, Error> loadMovies(vfs::IsoTree &tree, const std::string &file) {
	const auto entry = entryOf(tree, file, "FSHl");
	return entry ? formats::parseMovies(*entry) : std::unexpected(entry.error());
}

std::expected<formats::Program, Error> loadProgram(vfs::IsoTree &tree, const std::string &file) {
	const auto entry = entryOf(tree, file, "ZANM");
	return entry ? formats::parseProgram(*entry) : std::unexpected(entry.error());
}

std::expected<std::vector<formats::MissionCard>, Error> loadMissions(vfs::IsoTree &tree) {
	const auto entry = entryOf(tree, "PSP_GAME/USRDIR/RUN/LIBMISSI.ZDB", "MINl");
	return entry ? formats::parseMissionList(*entry) : std::unexpected(entry.error());
}

std::expected<std::string, Error> findMission(vfs::IsoTree &tree, std::uint32_t mission) {
	for (const auto &[key, file] : tree.entries()) {
		if (!key.ends_with("/sp.zdb") && !key.ends_with("/sp1.zdb") && !key.ends_with("/sp2.zdb")) {
			continue;
		}
		const auto entry = firstOf(tree, file, "MSNd");
		const auto name = entry ? formats::missionOf(*entry) : std::unexpected(entry.error());
		if (name && *name == mission) {
			return file.path.substr(0, file.path.rfind('/') + 1);
		}
	}
	return std::unexpected(Error{ErrorCode::OutOfRange, "no such mission on the disc"});
}

std::expected<Screens, Error> loadScreens(vfs::IsoTree &tree, cache::Store &store, const std::string &file) {
	const auto entry = entryOf(tree, file, "FSHl");
	if (!entry) {
		return std::unexpected(entry.error());
	}
	auto library = formats::parseMovies(*entry);
	if (!library) {
		return std::unexpected(library.error());
	}
	Screens screens{std::move(*library), {}};
	for (const formats::TextureRange &range : screens.library.textures) {
		const auto record = std::span<const std::byte>(*entry).subspan(range.offset, range.size);
		const auto info = formats::parseTexture(record);
		if (!info) {
			return std::unexpected(info.error());
		}
		auto picture = convert::convertTexture(store, record);
		if (!picture) {
			return std::unexpected(picture.error());
		}
		screens.textures.push_back({std::move(*picture), info->clamped});
	}
	return screens;
}

std::expected<formats::Texts, Error> loadTexts(vfs::IsoTree &tree) {
	for (const auto &[key, file] : tree.entries()) {
		if (!key.ends_with(".zdb")) {
			continue;
		}
		const auto entry = firstOf(tree, file, "LOCZ");
		if (entry) {
			return formats::Texts::parse(*entry);
		}
	}
	return std::unexpected(Error{ErrorCode::OutOfRange, "no table of texts on the disc"});
}

}  // namespace socom::assets
