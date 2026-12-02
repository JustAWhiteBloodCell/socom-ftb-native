#include "assets/interface.h"

#include <algorithm>

#include "formats/characters.h"
#include "formats/parts.h"
#include "formats/weapon.h"

namespace socom::assets {

namespace {

std::expected<std::vector<std::byte>, Error> firstOf(vfs::Tree &tree, const vfs::Entry &file, std::string_view type) {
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

std::expected<std::vector<std::byte>, Error> entryOf(vfs::Tree &tree, const std::string &file, std::string_view type) {
	const vfs::Entry *found = tree.find(file);
	if (found == nullptr || found->directory) {
		return std::unexpected(Error{ErrorCode::OutOfRange, file + ": no such file on the disc"});
	}
	return firstOf(tree, *found, type);
}

// Of a file with a mission for one player, by its key.
bool ofMission(std::string_view key) { return key.ends_with("/sp.zdb") || key.ends_with("/sp1.zdb") || key.ends_with("/sp2.zdb"); }

}  // namespace

std::expected<formats::MovieLibrary, Error> loadMovies(vfs::Tree &tree, const std::string &file) {
	const auto entry = entryOf(tree, file, "FSHl");
	return entry ? formats::parseMovies(*entry) : std::unexpected(entry.error());
}

std::expected<formats::Program, Error> loadProgram(vfs::Tree &tree, const std::string &file) {
	const auto entry = entryOf(tree, file, "ZANM");
	return entry ? formats::parseProgram(*entry) : std::unexpected(entry.error());
}

std::expected<std::vector<formats::MissionCard>, Error> loadMissions(vfs::Tree &tree) {
	const auto entry = entryOf(tree, "PSP_GAME/USRDIR/RUN/LIBMISSI.ZDB", "MINl");
	return entry ? formats::parseMissionList(*entry) : std::unexpected(entry.error());
}

std::expected<std::string, Error> findMission(vfs::Tree &tree, std::uint32_t mission) {
	for (const auto &[key, file] : tree.entries()) {
		if (!ofMission(key)) {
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

std::expected<std::vector<Variable>, Error> loadVariables(vfs::Tree &tree) {
	constexpr std::uint32_t kKept = 0x02000000;  // of the tag, docs/re/ui-missions.md
	const auto entry = entryOf(tree, "PSP_GAME/USRDIR/RUN/GLOBAL.ZDB", "VALV");
	const auto read = entry ? formats::parseVariables(*entry) : std::unexpected(entry.error());
	if (!read) {
		return std::unexpected(read.error());
	}
	std::vector<Variable> out;
	for (std::size_t i = 0; i < read->size(); ++i) {
		out.push_back({(*read)[i].first, (*read)[i].second, (formats::le32(*entry, 8 * i + 4) & kKept) != 0});
	}
	return out;
}

std::expected<std::map<std::uint32_t, Team>, Error> loadTeams(vfs::Tree &tree) {
	std::map<std::uint32_t, Team> out;
	for (const auto &[key, file] : tree.entries()) {
		if (!ofMission(key)) {
			continue;
		}
		const auto story = firstOf(tree, file, "MSNd"), people = firstOf(tree, file, "CHAR");
		if (!story || !people) {
			return std::unexpected(!story ? story.error() : people.error());
		}
		const auto mission = formats::missionOf(*story);
		const auto characters = formats::parseCharacters(*people);
		if (!mission || !characters) {
			return std::unexpected(!mission ? mission.error() : characters.error());
		}
		Team team;
		for (std::size_t i = 0; i < std::min(team.size(), characters->types.size()); ++i) {
			const std::vector<std::uint32_t> &items = characters->types[i].items;
			std::ranges::copy_n(items.begin(), static_cast<std::ptrdiff_t>(std::min(items.size(), team[i].items.size())), team[i].items.begin());
		}
		out.insert_or_assign(*mission, team);
	}
	return out;
}

std::expected<std::map<std::uint32_t, Offer>, Error> loadOffers(vfs::Tree &tree) {
	std::map<std::uint32_t, Offer> out;
	for (const auto &[key, file] : tree.entries()) {
		if (!ofMission(key)) {
			continue;
		}
		const std::string beside = file.path.substr(0, file.path.rfind('/') + 1) + "DYNAMIC.ZDB";
		if (tree.find(beside) == nullptr) {
			continue;
		}
		const auto story = firstOf(tree, file, "MSNd");
		const auto made = entryOf(tree, beside, "MSNd");
		auto mission = story ? formats::missionOf(*story) : std::unexpected(story.error());
		auto all = made ? formats::parseMission(*made) : std::unexpected(made.error());
		auto told = made ? formats::parseObjectiveTexts(*made) : std::unexpected(made.error());
		if (!mission || !all || !told) {
			return std::unexpected(!mission ? mission.error() : !all ? all.error() : told.error());
		}
		out.insert_or_assign(*mission, Offer{std::move(*all), std::move(*told)});
	}
	return out;
}

std::expected<Armory, Error> loadArmory(vfs::Tree &tree) {
	const auto entry = entryOf(tree, "PSP_GAME/USRDIR/RUN/GLOBAL.ZDB", "WEAP");
	auto weapons = entry ? formats::parseWeapons(*entry) : std::unexpected(entry.error());
	auto firearms = entry ? formats::parseFirearms(*entry) : std::unexpected(entry.error());
	if (!weapons || !firearms) {
		return std::unexpected(!weapons ? weapons.error() : firearms.error());
	}
	return Armory{std::move(*firearms), std::move(*weapons)};
}

std::expected<Screens::Texture, Error> loadPicture(vfs::Tree &tree, cache::Store &store, const std::string &directory, std::uint32_t hash) {
	for (const auto &[key, file] : tree.entries()) {
		if (!ofMission(key) || file.path.substr(0, file.path.rfind('/') + 1) != directory) {
			continue;
		}
		formats::FileSource source(tree, file);
		const auto zdb = formats::Zdb::open(source);
		if (!zdb) {
			return std::unexpected(zdb.error());
		}
		for (const formats::ZdbEntry &entry : zdb->entries()) {
			const auto data = entry.typeName() == "ASST" ? zdb->load(entry) : std::vector<std::byte>{};
			if (!data) {
				return std::unexpected(data.error());
			}
			const auto parts = data->empty() ? std::vector<formats::Part>{} : formats::parseParts(*data);
			if (!parts) {
				return std::unexpected(parts.error());
			}
			for (const formats::Part &part : *parts) {
				for (const formats::ObjectRange &range : part.textures) {
					const auto record = std::span<const std::byte>(*data).subspan(range.offset, range.size);
					const auto info = formats::parseTexture(record);
					if (!info || info->hash != hash) {
						continue;
					}
					auto picture = convert::convertTexture(store, record);
					if (!picture) {
						return std::unexpected(picture.error());
					}
					return Screens::Texture{std::move(*picture), info->clamped, hash};
				}
			}
		}
	}
	return std::unexpected(Error{ErrorCode::OutOfRange, "no such picture in the files of " + directory});
}

std::expected<Screens, Error> loadScreens(vfs::Tree &tree, cache::Store &store, const std::string &file) {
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
		screens.textures.push_back({std::move(*picture), info->clamped, info->hash});
	}
	return screens;
}

std::expected<formats::Texts, Error> loadTexts(vfs::Tree &tree) {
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

std::expected<formats::SoundList, Error> loadSoundList(vfs::Tree &tree) {
	const auto entry = entryOf(tree, "PSP_GAME/USRDIR/RUN/GLOBAL.ZDB", "ZSND");
	return entry ? formats::parseSoundList(*entry) : std::unexpected(entry.error());
}

std::expected<formats::SoundBank, Error> loadSoundBank(vfs::Tree &tree, std::string_view name) {
	const std::string path = "PSP_GAME/USRDIR/RUN/SOUNDS/" + std::string(name) + ".BNK";
	const auto file = tree.find(path);
	if (!file) {
		return std::unexpected(Error{ErrorCode::OutOfRange, "no file " + path});
	}
	// The largest has less than 2 MB.
	constexpr std::uint64_t kLargest = 16U << 20U;
	if (file->size > kLargest) {
		return std::unexpected(Error{ErrorCode::Unsupported, path + " is too large"});
	}
	std::vector<std::byte> bytes(static_cast<std::size_t>(file->size));
	if (auto done = tree.read(*file, 0, bytes); !done) {
		return std::unexpected(done.error());
	}
	return formats::parseSoundBank(bytes);
}

}  // namespace socom::assets
