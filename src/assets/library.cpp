#include "assets/library.h"

#include <algorithm>
#include <iterator>
#include <set>

#include "formats/bytes.h"
#include "formats/actions.h"
#include "formats/names.h"
#include "formats/parts.h"
#include "formats/sound_stream.h"
#include "formats/zar.h"

namespace socom::assets {

namespace {

bool holdsModels(const formats::ZdbEntry &entry) {
	return !entry.dependency && (entry.typeName() == "ASST" || entry.typeName() == "ISLE");
}

std::string directoryOf(const std::string &path) { return path.substr(0, path.rfind('/') + 1); }

}  // namespace

std::expected<std::unique_ptr<Library>, Error> Library::open(const std::string &image, cache::Store store, Game game) {
	auto disc = disc::openDisc(image);
	auto tree = disc ? vfs::IsoTree::open(std::move(*disc)) : std::unexpected(disc.error());
	if (!tree) {
		return std::unexpected(tree.error());
	}
	return over(std::make_unique<vfs::IsoTree>(std::move(*tree)), std::move(store), std::move(game));
}

std::unique_ptr<Library> Library::over(std::unique_ptr<vfs::Tree> tree, cache::Store store, Game game) {
	store.prune({{convert::kTextureConverter}});
	return std::unique_ptr<Library>(new Library(std::move(tree), std::move(store), std::move(game)));
}

std::vector<std::string> Library::files() const {
	std::vector<std::string> out;
	for (const auto &[key, entry] : tree_->entries()) {
		if (key.ends_with(".zdb")) {
			out.push_back(entry.path);
		}
	}
	return out;
}

std::expected<std::vector<EntryInfo>, Error> Library::entries(const std::string &file) {
	const vfs::Entry *found = tree_->find(file);
	if (found == nullptr || found->directory) {
		return std::unexpected(Error{ErrorCode::OutOfRange, file + ": no such file on the disc"});
	}
	formats::FileSource source(*tree_, *found);
	const auto zdb = formats::Zdb::open(source);
	if (!zdb) {
		return std::unexpected(zdb.error());
	}
	std::vector<EntryInfo> out;
	for (std::size_t i = 0; i < zdb->entries().size(); ++i) {
		const formats::ZdbEntry &entry = zdb->entries()[i];
		if (holdsModels(entry)) {
			out.push_back({i, entry.name, std::string(entry.typeName())});
		}
	}
	return out;
}

std::expected<std::vector<std::byte>, Error> Library::read(const std::string &file, std::size_t index) {
	const vfs::Entry *found = tree_->find(file);
	if (found == nullptr || found->directory) {
		return std::unexpected(Error{ErrorCode::OutOfRange, file + ": no such file on the disc"});
	}
	formats::FileSource source(*tree_, *found);
	const auto zdb = formats::Zdb::open(source);
	if (!zdb) {
		return std::unexpected(zdb.error());
	}
	if (index >= zdb->entries().size() || !holdsModels(zdb->entries()[index])) {
		return std::unexpected(Error{ErrorCode::OutOfRange, file + ": no model entry " + std::to_string(index)});
	}
	return zdb->load(zdb->entries()[index]);
}

Library::Records Library::recordsOf(std::span<const std::byte> entry) {
	Records out;
	const auto parts = formats::parseParts(entry);
	if (!parts) {
		return out;
	}
	for (const formats::Part &part : *parts) {
		for (const formats::ObjectRange &range : part.textures) {
			const auto record = entry.subspan(range.offset, range.size);
			if (const auto texture = formats::parseTexture(record)) {
				out.try_emplace(texture->hash, record.begin(), record.end());
			}
		}
	}
	return out;
}

const std::map<std::uint32_t, Library::Place> &Library::discIndex() {
	if (!discIndex_) {
		discIndex_.emplace();
		for (const std::string &file : files()) {
			const auto infos = entries(file);
			for (const EntryInfo &info : infos ? *infos : std::vector<EntryInfo>{}) {
				const auto data = read(file, info.index);
				for (const auto &[hash, record] : data ? recordsOf(*data) : Records{}) {
					discIndex_->try_emplace(hash, file, info.index);
				}
			}
		}
	}
	return *discIndex_;
}

bool drawnLate(const Asset &asset, const convert::Model::Batch &batch) {
	const auto texture = asset.textures.find(batch.material.texture);
	const bool translucent = batch.material.translucent || (texture != asset.textures.end() && texture->second.translucent);
	return batch.listed && !batch.material.secondGroup && translucent;
}

std::vector<convert::Matrix> carriedPlaces(const Asset &asset, const convert::LocalPose &pose) {
	using formats::node::multiply;
	std::vector<convert::Matrix> out(asset.pieces.size(), formats::node::kIdentity);
	if (asset.pieces.empty() || !asset.pieces.front().skeleton) {
		return out;
	}
	const auto nodes = convert::places(*asset.pieces.front().skeleton, pose);
	for (std::size_t i = 0; i < out.size(); ++i) {
		const auto &carried = asset.pieces[i].carried;
		if (carried && carried->node < nodes.size()) {
			const convert::Matrix &node = nodes[carried->node];
			out[i] = multiply(carried->place, carried->held ? multiply(convert::placeOf(pose.weapon), node) : node);
		}
	}
	return out;
}

convert::Model posed(const Asset &asset, std::span<const std::vector<convert::Matrix>> bones, std::span<const convert::Matrix> places) {
	convert::Model model;
	for (std::size_t i = 0; i < asset.pieces.size(); ++i) {
		const Piece &piece = asset.pieces[i];
		convert::append(model, piece.object, piece.mesh, asset.universe ? &*asset.universe : nullptr,
						piece.skeleton && i < bones.size() ? bones[i] : std::vector<convert::Matrix>{}, i < places.size() ? &places[i] : nullptr);
	}
	return model;
}

namespace {

// How many bones the lists of a piece name, if it is moved by bones.
std::size_t bonesOf(const Piece &piece) {
	std::size_t count = 0;
	for (const formats::DrawList &list : piece.mesh.lists) {
		for (const std::uint8_t bone : piece.skeleton ? std::span<const std::uint8_t>(list.bones) : std::span<const std::uint8_t>{}) {
			count = std::max<std::size_t>(count, std::size_t{bone} + 1);
		}
	}
	return count;
}

}  // namespace

// A palette is a matrix that changes nothing, and for each piece its bones and its place.
std::expected<std::vector<convert::Unposed>, Error> unposed(const Asset &asset) {
	std::vector<convert::Unposed> out;
	std::size_t next = 1;
	for (const Piece &piece : asset.pieces) {
		const std::size_t count = bonesOf(piece);
		if (next + count > UINT16_MAX) {
			return std::unexpected(Error{ErrorCode::Unsupported, "a model with too many bones"});
		}
		convert::appendUnposed(out, piece.object, piece.mesh, asset.universe.has_value(), piece.skeleton ? std::optional(static_cast<std::uint16_t>(next)) : std::nullopt, static_cast<std::uint16_t>(next + count));
		next += count + 1;
	}
	return out;
}

std::vector<convert::Matrix> palette(const Asset &asset, std::span<const std::vector<convert::Matrix>> bones, std::span<const convert::Matrix> places) {
	std::vector<convert::Matrix> out{formats::node::kIdentity};
	for (std::size_t i = 0; i < asset.pieces.size(); ++i) {
		const std::size_t count = bonesOf(asset.pieces[i]);
		for (std::size_t k = 0; k < count; ++k) {
			out.push_back(i < bones.size() && k < bones[i].size() ? bones[i][k] : formats::node::kIdentity);
		}
		out.push_back(i < places.size() ? places[i] : formats::node::kIdentity);
	}
	return out;
}

std::expected<std::vector<std::vector<std::byte>>, Error> Library::ofType(const std::string &file, std::string_view type, std::string_view name) {
	const vfs::Entry *found = tree_->find(file);
	if (found == nullptr || found->directory) {
		return std::unexpected(Error{ErrorCode::OutOfRange, file + ": no such file on the disc"});
	}
	formats::FileSource source(*tree_, *found);
	const auto zdb = formats::Zdb::open(source);
	if (!zdb) {
		return std::unexpected(zdb.error());
	}
	std::vector<std::vector<std::byte>> out;
	for (const formats::ZdbEntry &entry : zdb->entries()) {
		if (entry.typeName() == type && (name.empty() || entry.name == name) && !entry.dependency) {
			auto data = zdb->load(entry);
			if (!data) {
				return std::unexpected(data.error());
			}
			out.push_back(std::move(*data));
		}
	}
	return out;
}

void Library::addModel(Asset &asset, std::uint32_t hash, std::span<const std::string> from, const std::optional<Carried> &carried) {
	for (const std::string &file : from) {
		const auto all = ofType(file, "ASST");
		for (const auto &data : all ? *all : std::vector<std::vector<std::byte>>{}) {
			const auto parts = formats::parseParts(data);
			const auto found = parts ? formats::findModel(data, *parts, hash) : std::unexpected(parts.error());
			if (!found) {
				++asset.refused[found.error().message];
				continue;
			}
			if (!*found) {
				continue;
			}
			std::map<std::size_t, std::size_t> sizes;
			for (const formats::Part &part : *parts) {
				for (const formats::ObjectRange &range : part.meshes) {
					sizes.emplace(range.offset, range.size);
				}
			}
			for (const formats::ModelMesh &there : **found) {
				const auto size = sizes.find(there.mesh);
				const auto object = size == sizes.end() ? std::span<const std::byte>{} : std::span<const std::byte>(data).subspan(there.mesh, size->second);
				const auto mesh = game_.readers.mesh->read(object);
				const auto skeleton = mesh && !carried ? formats::findSkeleton(data, *parts, there.mesh) : std::optional<formats::Skeleton>{};
				if (!mesh || !skeleton) {
					++asset.refused[!mesh ? mesh.error().message : skeleton.error().message];
					continue;
				}
				std::optional<Carried> own = carried;
				if (own) {
					own->place = formats::node::multiply(there.place, own->place);
				}
				convert::append(asset.model, object, *mesh, asset.universe ? &*asset.universe : nullptr);
				asset.pieces.push_back({{object.begin(), object.end()}, *mesh, *skeleton, own});
			}
			return;
		}
	}
	++asset.refused["a model is not in its files"];
}

std::expected<Library::MissionFiles, Error> Library::missionFiles(const std::string &level) const {
	const std::string directory = directoryOf(level);
	MissionFiles out;
	for (const std::string &candidate : files()) {
		const std::string name = candidate.starts_with(directory) ? candidate.substr(directory.size()) : "";
		// The story of a mission, and not its other kinds of game.
		const Layout &layout = game_.files;
		const auto ofMission = [&](const std::string &pattern) { return matches(pattern, name); };
		if (!name.empty() && (dynamic_ ? name == layout.dynamic : std::ranges::any_of(layout.missions, ofMission))) {
			out.mission = candidate;
			out.common = directory + layout.common + name;
		}
		out.global = candidate.ends_with("/" + layout.global) ? candidate : out.global;
	}
	if (out.mission.empty() || out.global.empty()) {
		return std::unexpected(Error{ErrorCode::Unsupported, level + ": no mission for one player there, so no player"});
	}
	return out;
}

std::expected<formats::Characters, Error> Library::characters(const MissionFiles &from) {
	const std::string &file = game_.files.globalCast ? from.global : from.mission;
	const auto entries = ofType(file, "CHAR");
	if (!entries || entries->empty()) {
		return std::unexpected(Error{ErrorCode::Unsupported, file + ": no characters"});
	}
	auto all = game_.readers.characters->read(entries->front());
	if (all && game_.cast == Cast::Named) {
		// The player's type first, then the teammate's, as they are where the team's records say.
		const auto named = ofType(from.mission, "MSNv");
		auto people = named && !named->empty() ? game_.readers.named->read(named->front()) : std::unexpected(Error{ErrorCode::Unsupported, from.mission + ": no named people"});
		if (!people) {
			return std::unexpected(people.error());
		}
		const formats::NamedReader::Team team = game_.readers.named->team();
		std::size_t next = 0;
		for (const std::size_t member : {team.player, team.mate}) {
			if (member >= people->size()) {
				return std::unexpected(Error{ErrorCode::Unsupported, from.mission + ": no record of the team's member " + std::to_string(member)});
			}
			const std::uint32_t type = (*people)[member].type;
			const auto found = std::ranges::find(all->types, type, &formats::Characters::Type::name);
			if (found < all->types.begin() + static_cast<std::ptrdiff_t>(next)) {
				continue;  // both are of one type
			}
			if (found == all->types.end()) {
				return std::unexpected(Error{ErrorCode::Unsupported, file + ": no character of the type that the team's member " + std::to_string(member) + " is"});
			}
			std::rotate(all->types.begin() + static_cast<std::ptrdiff_t>(next), found, found + 1);
			++next;
		}
	}
	if (all && !items_.empty() && !all->types.empty()) {
		all->types.front().items = items_;
	}
	return all;
}

std::vector<Worn> wornWeapons(std::span<const std::uint32_t> names, std::span<const std::uint8_t> sidearms, bool second, std::uint32_t inHands) {
	std::vector<Worn> out(names.size(), Worn::Not);
	std::optional<std::size_t> hands, first;
	for (std::size_t i = 0; i < names.size(); ++i) {
		if (names[i] == 0) {
			continue;
		}
		if (!first) {
			first = i;
		} else if (!hands && inHands == 0 && second) {
			hands = i;
		}
		if (inHands != 0 && names[i] == inHands && !hands) {
			hands = i;
		}
	}
	if (inHands == 0 && !second) {
		hands = first;
	}
	for (std::size_t i = 0; i < names.size(); ++i) {
		if (names[i] == 0) {
			continue;
		}
		out[i] = i == hands ? Worn::Hands : i == first ? Worn::Back : i < sidearms.size() && sidearms[i] != 0 ? Worn::Side : Worn::Not;
	}
	return out;
}

std::expected<Asset, Error> Library::player(const std::string &level, bool second, std::uint32_t inHands) {
	const auto files = missionFiles(level);
	const auto all = files ? characters(*files) : std::unexpected(files.error());
	if (!all) {
		return std::unexpected(all.error());
	}
	if (all->types.empty()) {
		return std::unexpected(Error{ErrorCode::Unsupported, files->mission + ": no characters"});
	}
	// The player is the first.
	return dress(level, *files, *all, all->types.front(), second, inHands);
}

std::expected<Asset, Error> Library::person(const std::string &level, std::uint32_t type) {
	const auto files = missionFiles(level);
	const auto all = files ? characters(*files) : std::unexpected(files.error());
	if (!all) {
		return std::unexpected(all.error());
	}
	const auto found = std::ranges::find(all->types, type, &formats::Characters::Type::name);
	if (found == all->types.end()) {
		return std::unexpected(Error{ErrorCode::OutOfRange, files->mission + ": no such type of character"});
	}
	return dress(level, *files, *all, *found);
}

std::expected<Asset, Error> Library::dressed(const std::string &level, std::size_t place, std::span<const std::uint32_t> items) {
	const auto files = missionFiles(level);
	const auto all = files ? characters(*files) : std::unexpected(files.error());
	if (!all) {
		return std::unexpected(all.error());
	}
	if (place >= all->types.size()) {
		return std::unexpected(Error{ErrorCode::OutOfRange, files->mission + ": no character in that place"});
	}
	formats::Characters::Type type = all->types[place];
	type.items.assign(items.begin(), items.end());
	return dress(level, *files, *all, type);
}

std::expected<std::vector<Library::Pictured>, Error> Library::pictured(const std::string &level, std::uint32_t text) {
	const auto files = missionFiles(level);
	const auto all = files ? characters(*files) : std::unexpected(files.error());
	if (!all || all->types.empty()) {
		return std::unexpected(Error{ErrorCode::Unsupported, level + ": nobody who carries weapons"});
	}
	return pictured(level, text, all->types.front().items);
}

std::expected<std::vector<Library::Pictured>, Error> Library::pictured(const std::string &level, std::uint32_t text, std::span<const std::uint32_t> on) {
	const auto files = missionFiles(level);
	const auto entries = files ? ofType(files->global, "WEAP") : std::unexpected(files.error());
	if (!entries || entries->empty()) {
		return std::unexpected(Error{ErrorCode::Unsupported, level + ": no weapons"});
	}
	const auto weapons = game_.readers.weapons->models(entries->front());
	if (!weapons) {
		return std::unexpected(weapons.error());
	}
	const auto found = std::ranges::find(weapons->weapons, text, &formats::Weapons::Weapon::text);
	const std::array<std::string, 2> from{files->common, files->global};
	std::vector<Pictured> out;
	const auto other = std::ranges::find(weapons->others, text, &formats::Weapons::Attachment::text);
	const auto attached = std::ranges::find(weapons->attachments, text, &formats::Weapons::Attachment::text);
	if (text != 0 && found == weapons->weapons.end() && other == weapons->others.end() && attached != weapons->attachments.end() && attached->model != 0) {
		Pictured one{{}, formats::node::kIdentity};
		addModel(one.asset, attached->model, from, std::nullopt);
		one.asset.meshes = one.asset.pieces.size();
		addTextures(one.asset, {}, files->common);
		out.push_back(std::move(one));
		return out;
	}
	if (text != 0 && found == weapons->weapons.end() && other != weapons->others.end() && other->model != 0) {
		Pictured one{{}, formats::node::kIdentity};
		addModel(one.asset, other->model, from, std::nullopt);
		one.asset.meshes = one.asset.pieces.size();
		addTextures(one.asset, {}, files->common);
		out.push_back(std::move(one));
		return out;
	}
	if (text == 0 || found == weapons->weapons.end()) {
		return std::unexpected(Error{ErrorCode::OutOfRange, level + ": nothing to carry is called so"});
	}
	auto itself = item(level, found->name);
	if (!itself) {
		return std::unexpected(itself.error());
	}
	out.push_back({std::move(*itself), formats::node::kIdentity});
	for (const std::uint32_t name : on) {
		for (const formats::Weapons::Point &point : found->points) {
			const formats::Weapons::Attachment &attachment = weapons->attachments[point.attachment];
			if (attachment.name != name || attachment.model == 0) {
				continue;
			}
			Pictured one{{}, point.place};
			addModel(one.asset, attachment.model, from, std::nullopt);
			if (!one.asset.model.batches.empty()) {
				one.asset.meshes = one.asset.pieces.size();
				addTextures(one.asset, {}, files->common);
				out.push_back(std::move(one));
			}
		}
	}
	return out;
}

std::expected<Asset, Error> Library::item(const std::string &level, std::uint32_t name) {
	const auto files = missionFiles(level);
	const auto entries = files ? ofType(files->global, "WEAP") : std::unexpected(files.error());
	if (!entries || entries->empty()) {
		return std::unexpected(Error{ErrorCode::Unsupported, level + ": no weapons"});
	}
	const auto weapons = game_.readers.weapons->models(entries->front());
	if (!weapons) {
		return std::unexpected(weapons.error());
	}
	const auto found = std::ranges::find(weapons->weapons, name, &formats::Weapons::Weapon::name);
	if (found == weapons->weapons.end() || found->model == 0) {
		return std::unexpected(Error{ErrorCode::OutOfRange, level + ": no such thing to carry"});
	}
	Asset asset;
	if (const auto *universe = universeFor(level); universe != nullptr) {
		asset.lights = universe->first;
		asset.universe = universe->second;
	}
	const std::array<std::string, 2> from{files->common, files->global};
	addModel(asset, found->model, from, std::nullopt);
	if (asset.model.batches.empty()) {
		return std::unexpected(Error{ErrorCode::Unsupported, level + ": no model of something to carry"});
	}
	asset.meshes = asset.pieces.size();
	addTextures(asset, {}, files->common);
	return asset;
}

std::expected<Asset, Error> Library::round(const std::string &level, std::uint32_t weapon) {
	const auto files = missionFiles(level);
	const auto entries = files ? ofType(files->global, "WEAP") : std::unexpected(files.error());
	const auto firearms = entries && !entries->empty() ? game_.readers.weapons->firearms(entries->front()) : std::unexpected(Error{ErrorCode::Unsupported, level + ": no weapons"});
	if (!firearms) {
		return std::unexpected(firearms.error());
	}
	const auto found = std::ranges::find(firearms->weapons, weapon, &formats::Firearm::name);
	if (found == firearms->weapons.end() || found->ammunition >= firearms->ammunition.size() || firearms->ammunition[found->ammunition].model == 0) {
		return std::unexpected(Error{ErrorCode::OutOfRange, level + ": nothing that it fires is drawn"});
	}
	Asset asset;
	if (const auto *universe = universeFor(level); universe != nullptr) {
		asset.lights = universe->first;
		asset.universe = universe->second;
	}
	const std::array<std::string, 2> from{files->common, files->global};
	addModel(asset, firearms->ammunition[found->ammunition].model, from, std::nullopt);
	if (asset.model.batches.empty()) {
		return std::unexpected(Error{ErrorCode::Unsupported, level + ": no model of what is fired"});
	}
	asset.meshes = asset.pieces.size();
	addTextures(asset, {}, files->common);
	return asset;
}

std::optional<std::size_t> Library::mate(std::uint32_t sidekick, std::size_t characters, std::size_t choices) {
	// Without a choice the game's mate is second, as characters() puts them; with one, those to choose from follow the
	// player, and a mission without all of them has no teammate.
	if (choices == 0) {
		return characters >= 2 ? std::optional<std::size_t>{1} : std::nullopt;
	}
	if (sidekick >= choices || characters < choices + 1) {
		return std::nullopt;
	}
	return sidekick + 1;
}

std::expected<std::uint32_t, Error> Library::teammate(const std::string &level, std::uint32_t sidekick) {
	const auto files = missionFiles(level);
	const auto all = files ? characters(*files) : std::unexpected(files.error());
	if (!all) {
		return std::unexpected(all.error());
	}
	const auto at = mate(sidekick, all->types.size(), game_.readers.named->team().choices);
	if (!at) {
		return std::unexpected(Error{ErrorCode::Unsupported, files->mission + ": no teammate " + std::to_string(sidekick)});
	}
	return all->types[*at].name;
}

std::expected<Library::Arms, Error> Library::arms(const std::string &level) {
	const auto files = missionFiles(level);
	auto all = files ? characters(*files) : std::unexpected(files.error());
	if (!all) {
		return std::unexpected(all.error());
	}
	const auto entries = ofType(files->global, "WEAP");
	if (!entries || entries->empty()) {
		return std::unexpected(Error{ErrorCode::Unsupported, files->global + ": no weapons"});
	}
	auto firearms = game_.readers.weapons->firearms(entries->front());
	if (!firearms) {
		return std::unexpected(firearms.error());
	}
	return Arms{std::move(*all), std::move(*firearms)};
}

std::expected<Library::Effects, Error> Library::effects(const std::string &level) {
	const auto files = missionFiles(level);
	if (!files) {
		return std::unexpected(files.error());
	}
	const auto weapons = ofType(files->global, "WEAP"), materials = ofType(files->global, "MATL");
	if (!weapons || !materials || weapons->empty() || materials->empty()) {
		return std::unexpected(Error{ErrorCode::Unsupported, files->global + ": no weapons, or no materials"});
	}
	auto shown = game_.readers.weapons->effects(weapons->front());
	auto names = formats::parseMaterials(materials->front());
	if (!shown || !names) {
		return std::unexpected(!shown ? shown.error() : names.error());
	}
	return Effects{std::move(*shown), std::move(*names)};
}

std::expected<Library::Sounds, Error> Library::sounds(const std::string &level) {
	const auto files = missionFiles(level);
	if (!files) {
		return std::unexpected(files.error());
	}
	const auto banks = ofType(files->mission, "BANK"), weapons = ofType(files->global, "WEAP"), materials = ofType(files->global, "MATL");
	const auto people = ofType(game_.files.globalCast ? files->global : files->mission, "CHAR"), palettes = ofType(files->global, "APAL");
	if (!banks || !weapons || !materials || !people || banks->empty() || weapons->empty() || materials->empty() || people->empty()) {
		return std::unexpected(Error{ErrorCode::Unsupported, files->mission + ": no banks of sounds, weapons, materials or characters"});
	}
	using Reloads = std::map<std::uint32_t, std::uint32_t>;
	std::vector<std::string> missing;
	auto names = formats::parseBankNames(banks->front());
	auto steps = formats::parseStepSounds(materials->front());
	auto reloads = game_.reloads ? formats::parseReloadSounds(weapons->front()) : std::expected<Reloads, formats::Error>{};
	auto voices = game_.voices ? formats::parseVoices(people->front()) : std::expected<std::map<std::uint32_t, formats::Voice>, formats::Error>{};
	const auto types = game_.voices ? formats::parseCharacters(people->front()) : std::expected<formats::Characters, formats::Error>{};
	auto music = formats::parseMusic(banks->front());
	if (!names || !steps || !reloads || !voices || !types || !music) {
		return std::unexpected(!names ? names.error() : !steps ? steps.error() : !reloads ? reloads.error() : !voices ? voices.error() : !types ? types.error() : music.error());
	}
	if (!game_.reloads) {
		missing.emplace_back("the sounds of reloading: where this game's weapons name them is not known");
	}
	if (!game_.voices) {
		missing.emplace_back("what people say: where this game's characters name it is not known");
	}
	// Without a palette there is no ambience, and the rest is as it was.
	auto ambience = palettes && !palettes->empty() ? formats::parseAmbience(palettes->front()) : std::expected<std::vector<std::uint32_t>, formats::Error>{};
	if (!ambience) {
		return std::unexpected(ambience.error());
	}
	return Sounds{std::move(*names), std::move(*steps), std::move(*reloads), std::move(*voices), types->types.empty() ? 0 : types->types.front().name, std::move(*music), std::move(*ambience),
				  std::move(missing)};
}

std::expected<std::vector<formats::Usable>, Error> Library::usables(const std::string &level) {
	std::vector<formats::Usable> out;
	for (const std::string &file : files()) {
		if (directoryOf(file) != directoryOf(level)) {
			continue;
		}
		const auto entries = ofType(file, "ACTN");
		for (const auto &entry : entries ? *entries : std::vector<std::vector<std::byte>>{}) {
			const auto some = formats::parseUsables(entry);
			if (!some) {
				return std::unexpected(some.error());
			}
			out.insert(out.end(), some->begin(), some->end());
		}
	}
	return out;
}

Asset Library::pictures(std::span<const std::uint32_t> hashes) {
	Asset out;
	for (const std::uint32_t hash : hashes) {
		out.model.batches.emplace_back().material.texture = hash;
	}
	addTextures(out, {}, "");
	out.model.batches.clear();
	return out;
}

std::expected<formats::AiGrid, Error> Library::ways(const std::string &level) {
	const auto entries = ofType(level, "AIMi");
	if (!entries || entries->empty()) {
		return std::unexpected(Error{ErrorCode::Unsupported, level + ": no grid of ways"});
	}
	return formats::parseAiGrid(entries->front());
}

std::expected<Library::Concealment, Error> Library::concealment(const std::string &level) {
	const auto files = missionFiles(level);
	const auto all = files ? characters(*files) : std::unexpected(files.error());
	const auto settings = files ? ofType(files->mission, "MISN") : std::unexpected(files.error());
	if (!all || !settings) {
		return std::unexpected(!all ? all.error() : settings.error());
	}
	if (settings->empty()) {
		return std::unexpected(Error{ErrorCode::Unsupported, files->mission + ": no MISN entry"});
	}
	const auto own = formats::parseConcealment(settings->front());
	if (!own) {
		return std::unexpected(own.error());
	}
	Concealment out{*own, {}};
	for (const formats::Characters::Type &type : all->types) {
		out.characters.emplace_back(type.name, type.concealment);
	}
	return out;
}

std::expected<Library::Population, Error> Library::mission(const std::string &level) {
	const auto files = missionFiles(level);
	if (!files) {
		return std::unexpected(files.error());
	}
	// The entry the game's reader takes: of its type, and of its name if it has one.
	const formats::MissionReader &reader = *game_.readers.mission;
	const formats::MissionEntry wanted = reader.entry();
	const auto missions = ofType(files->mission, wanted.type, wanted.name), maps = ofType(files->mission, "AIMm");
	if (!missions || !maps || missions->empty() || maps->empty()) {
		const std::string what = wanted.name.empty() ? std::string(wanted.type) : std::string(wanted.type) + " " + std::string(wanted.name);
		return std::unexpected(Error{ErrorCode::Unsupported, files->mission + ": no " + what + " entry, or no maps"});
	}
	auto people = reader.read(missions->front());
	auto regions = formats::readRegions(maps->front(), game_.regions);
	if (!people || !regions) {
		return std::unexpected(!people ? people.error() : regions.error());
	}
	const auto named = ofType(files->mission, "MSNv");
	if (named && !named->empty()) {
		auto read = game_.readers.named->read(named->front());
		if (!read) {
			return std::unexpected(read.error());
		}
		people->named = std::move(*read);
		people->team = game_.readers.named->team();
	}
	// What is called from the air is asked of the first map, which is the one that was measured. docs/re/gameplay-missions.md
	constexpr std::uint64_t kMostCells = 1u << 22;
	if (const auto grid = ways(level); grid && !grid->maps.empty() && std::uint64_t{grid->maps.front().width} * grid->maps.front().rows.size() <= kMostCells) {
		const formats::AiGrid::Map &map = grid->maps.front();
		formats::Regions::Sky &sky = regions->skies.emplace_back();
		sky = {{map.low[0], map.low[2]}, map.width, static_cast<std::uint32_t>(map.rows.size()), {}};
		for (std::uint32_t z = 0; z < sky.depth; ++z) {
			for (std::uint32_t x = 0; x < sky.width; ++x) {
				sky.open.push_back(!map.roofedAt(x, z));
			}
		}
	}
	return Population{std::move(*people), std::move(*regions)};
}

std::expected<std::vector<formats::LineMap>, Error> Library::lineMaps(const std::string &level) {
	const auto files = missionFiles(level);
	const auto maps = files ? ofType(files->mission, "AIMm") : std::unexpected(files.error());
	if (!maps) {
		return std::unexpected(maps.error());
	}
	if (maps->empty()) {
		return std::unexpected(Error{ErrorCode::Unsupported, files->mission + ": no maps"});
	}
	return formats::readLineMaps(maps->front(), game_.regions);
}

std::expected<std::vector<formats::ObjectiveName>, Error> Library::objectiveNames(const std::string &level) {
	const auto files = missionFiles(level);
	const auto lists = files ? ofType(files->mission, "ZRDR", "objective_list.rdr") : std::unexpected(files.error());
	if (!lists) {
		return std::unexpected(lists.error());
	}
	if (lists->empty()) {
		return std::unexpected(Error{ErrorCode::Unsupported, files->mission + ": no objective_list.rdr"});
	}
	return formats::readObjectiveNames(lists->front());
}

namespace {

// The stream that is heard as a sound. Of those in three voices the last, the one that was: what chooses is not known.
std::optional<std::uint32_t> spoken(const formats::SoundList &list, std::uint32_t name) {
	const auto found = list.find(name);
	if (found == list.end()) {
		return std::nullopt;
	}
	if (found->second.kind == formats::ListedSound::Kind::Choice && !found->second.choices.empty()) {
		return list.contains(found->second.choices.back()) ? std::optional(found->second.choices.back()) : std::nullopt;
	}
	return name;
}

}  // namespace

std::expected<Library::Scripts, Error> Library::scripts(const std::string &level) {
	const auto own = missionFiles(level);
	if (!own) {
		return std::unexpected(own.error());
	}
	// The mission's, the level's and those of the directory's common file, which is the one with a universe. Then those of the files that come
	// with a scene, which have nothing of a mission: what is called, or used, can be there.
	std::vector<std::string> from{own->mission}, scenes;
	for (const std::string &file : files()) {
		if (file == level) {
			from.push_back(file);
		} else if (directoryOf(file) == directoryOf(level) && file != own->mission) {
			const auto universes = ofType(file, "UNIV");
			if (universes && !universes->empty()) {
				from.push_back(file);
				continue;
			}
			const auto has = [&](std::string_view type) {
				const auto some = ofType(file, type);
				return some && !some->empty();
			};
			if (has("ZANM") && !has("MISN") && !has("ISLE")) {
				scenes.push_back(file);
			}
		}
	}
	from.insert(from.end(), scenes.begin(), scenes.end());
	Scripts out;
	for (const std::string &file : from) {
		const auto entries = ofType(file, "ZANM");
		if (!entries) {
			return std::unexpected(entries.error());
		}
		for (const auto &entry : *entries) {
			auto program = formats::readProgram(entry, *game_.readers.commands);
			if (!program) {
				return std::unexpected(program.error());
			}
			for (formats::Script &script : program->scripts) {
				script.motions = out.program.motions.size();
				script.scenes = static_cast<std::size_t>(std::ranges::find(scenes, file) - scenes.begin()) + 1;
				script.scenes = script.scenes > scenes.size() ? 0 : script.scenes;
			}
			std::ranges::move(program->scripts, std::back_inserter(out.program.scripts));
			std::ranges::move(program->motions, std::back_inserter(out.program.motions));
		}
	}
	for (const std::string &file : {own->global, own->mission}) {
		const auto entries = ofType(file, "VALV");
		if (!entries) {
			return std::unexpected(entries.error());
		}
		for (const auto &entry : *entries) {
			const auto variables = formats::parseVariables(entry);
			if (!variables) {
				return std::unexpected(variables.error());
			}
			out.variables.insert(out.variables.end(), variables->begin(), variables->end());
		}
	}
	out.program.lines = lines(out.program, own->global);
	return out;
}

std::map<std::uint32_t, formats::Line> Library::lines(const formats::Program &program, const std::string &global) {
	std::map<std::uint32_t, formats::Line> out;
	const auto entries = ofType(global, "ZSND");
	const auto list = entries && !entries->empty() ? game_.readers.sounds->list(entries->front()) : std::unexpected(Error{});
	for (const formats::Script &script : program.scripts) {
		for (const formats::Block &block : script.blocks) {
			for (const formats::Command &command : block.commands) {
				if (command.is(formats::Op::Say)) {
					for (const std::uint32_t name : formats::linesOf(script, command)) {
						out.try_emplace(name);
					}
				} else if (command.is(formats::Op::Sound) && command.operands.size() > 1 && command.operands[1] < script.symbols.size()) {
					// What scenes have said, where there are words for it.
					const std::uint32_t name = script.symbols[command.operands[1]];
					if (const auto found = list ? list->find(name) : decltype(list->find(name)){}; list && found != list->end() && found->second.text != 0) {
						out.try_emplace(name);
					}
				}
			}
		}
	}
	std::map<std::uint32_t, float> seconds;  // of files
	for (const char *path : {"PSP_GAME/USRDIR/RUN/SOUNDS/VAGSTORE.ZAR", "PSP_GAME/USRDIR/RUN/SOUNDS/VAGS_ENG.ZAR"}) {
		const vfs::Entry *file = list ? tree_->find(path) : nullptr;
		if (file == nullptr) {
			continue;
		}
		formats::FileSource source(*tree_, *file);
		const auto archive = formats::Zar::open(source);
		std::set<std::uint32_t> wanted;
		for (const auto &[name, line] : out) {
			const auto sound = spoken(*list, name);
			if (const auto found = sound ? list->find(*sound) : list->end(); found != list->end()) {
				wanted.insert(found->second.file);
			}
		}
		for (const formats::ZarEntry &entry : archive ? archive->entries() : std::vector<formats::ZarEntry>{}) {
			const std::uint32_t name = formats::nameHash(entry.name);
			if (wanted.contains(name) && !seconds.contains(name)) {
				if (const auto stream = formats::parseSoundStream(source, entry.offset, entry.size)) {
					const std::uint64_t samples = stream->frames * formats::SoundStream::kFrameSamples;
					seconds[name] = static_cast<float>(samples - std::min<std::uint64_t>(stream->skipped, samples)) / static_cast<float>(stream->rate);
				}
			}
		}
	}
	std::erase_if(out, [&](auto &one) {
		const auto sound = list ? spoken(*list, one.first) : std::nullopt;
		if (!sound) {
			return true;
		}
		const formats::ListedSound &listed = list->at(*sound);
		const auto time = seconds.find(listed.file);
		one.second = {*sound, time == seconds.end() ? 0 : time->second, listed.text, listed.shown};
		return false;
	});
	return out;
}

std::expected<Asset, Error> Library::dress(const std::string &level, const MissionFiles &files, const formats::Characters &characters, const formats::Characters::Type &type, bool second, std::uint32_t inHands) {
	// The names of texts that the game has, as CRC-32.
	constexpr std::uint32_t kHand = 0xF708CF93, kHolster = 0x80F960DE, kSatchel = 0xBCCFFFDC, kSecondary = 0x5F916AFA, kBack = 0x909BECC0;
	const auto weaponEntries = ofType(files.global, "WEAP");
	if (!weaponEntries || weaponEntries->empty()) {
		return std::unexpected(Error{ErrorCode::Unsupported, files.global + ": no weapons"});
	}
	const auto weapons = game_.readers.weapons->models(weaponEntries->front());
	if (!weapons) {
		return std::unexpected(weapons.error());
	}
	Asset asset;
	asset.kind = type.kind;
	const auto *universe = universeFor(level);
	asset.lights = universe != nullptr ? universe->first : "";
	if (universe != nullptr) {
		asset.universe = universe->second;
	}
	const std::array<std::string, 2> from{files.common, files.global};
	addModel(asset, type.model, from, std::nullopt);
	if (asset.pieces.empty() || !asset.pieces.front().skeleton) {
		return std::unexpected(Error{ErrorCode::Unsupported, files.mission + ": a character's model is not there"});
	}
	const auto nodeOf = [&](std::uint32_t name) -> std::optional<std::size_t> {
		const auto &nodes = asset.pieces.front().skeleton->nodes;
		const auto found = std::ranges::find(nodes, name, &formats::SkeletonNode::hash);
		return found == nodes.end() ? std::nullopt : std::optional(static_cast<std::size_t>(found - nodes.begin()));
	};
	// On a mount.
	const auto wear = [&](std::uint32_t model, std::uint32_t mountName) {
		const auto mount = std::ranges::find(characters.mounts, mountName, &formats::Characters::Mount::name);
		const auto node = mount == characters.mounts.end() ? std::nullopt : nodeOf(mount->bone);
		if (!node) {
			++asset.refused["nothing to wear a piece on"];
			return;
		}
		addModel(asset, model, from, Carried{*node, mount->place, false});
	};
	for (const std::size_t i : type.gear) {
		// The satchel is there, but hidden.
		if (characters.gear[i].name != kSatchel) {
			wear(characters.gear[i].model, characters.gear[i].mount);
		}
	}
	const auto weaponOf = [&](std::size_t item) {
		const std::uint32_t name = item < type.items.size() ? type.items[item] : 0;
		const auto found = std::ranges::find(weapons->weapons, name, &formats::Weapons::Weapon::name);
		return found == weapons->weapons.end() || found->model == 0 ? nullptr : &*found;
	};
	std::vector<std::uint32_t> names(type.items.size());
	std::vector<std::uint8_t> sidearms(type.items.size());
	for (std::size_t i = 0; i < type.items.size(); ++i) {
		const auto *weapon = weaponOf(i);
		names[i] = weapon == nullptr ? 0 : weapon->name;
		sidearms[i] = weapon != nullptr && weapon->sort == kSecondary ? 1 : 0;
	}
	const auto worn = wornWeapons(names, sidearms, second, inHands);
	for (std::size_t i = 0; i < type.items.size(); ++i) {
		const auto *weapon = weaponOf(i);
		if (weapon == nullptr || worn[i] == Worn::Not) {
			continue;
		}
		if (worn[i] == Worn::Side) {
			wear(weapon->model, kHolster);
			continue;
		}
		if (worn[i] == Worn::Back) {
			wear(weapon->model, kBack);
			const auto mount = std::ranges::find(characters.mounts, kBack, &formats::Characters::Mount::name);
			const auto node = mount == characters.mounts.end() ? std::nullopt : nodeOf(mount->bone);
			for (const std::uint32_t item : type.items) {
				for (const formats::Weapons::Point &point : weapon->points) {
					const formats::Weapons::Attachment &attachment = weapons->attachments[point.attachment];
					if (node && attachment.name == item && attachment.model != 0) {
						addModel(asset, attachment.model, from, Carried{*node, formats::node::multiply(point.place, mount->place), false});
					}
				}
			}
			continue;
		}
		asset.weapon = weapon->name;
		if (const auto shown = game_.readers.weapons->effects(weaponEntries->front())) {
			asset.quiet = std::ranges::any_of(weapon->points, [&](const formats::Weapons::Point &point) {
				const std::uint32_t name = weapons->attachments[point.attachment].name;
				return std::ranges::contains(type.items, name) && std::ranges::contains(shown->barrels, name);
			});
		}
		if (const auto node = nodeOf(kHand)) {
			addModel(asset, weapon->model, from, Carried{*node, formats::node::kIdentity, true});
			for (const std::uint32_t item : type.items) {
				for (const formats::Weapons::Point &point : weapon->points) {
					const formats::Weapons::Attachment &attachment = weapons->attachments[point.attachment];
					if (attachment.name == item && attachment.model != 0) {
						addModel(asset, attachment.model, from, Carried{*node, point.place, true});
					}
				}
			}
		}
	}
	// The same clothes for another climate.
	const std::map<std::uint32_t, std::uint32_t> other(type.textures.begin(), type.textures.end());
	const auto change = [&](std::uint32_t &texture) {
		if (const auto found = other.find(texture); found != other.end()) {
			texture = found->second;
		}
	};
	for (convert::Model::Batch &batch : asset.model.batches) {
		change(batch.material.texture);
	}
	for (Piece &piece : asset.pieces) {
		for (formats::Material &material : piece.mesh.materials) {
			change(material.texture);
		}
	}
	asset.meshes = asset.pieces.size();
	addTextures(asset, {}, files.common);
	return asset;
}

std::expected<std::optional<formats::Placing>, Error> Library::start(const std::string &level, std::uint32_t name) {
	// Of the scripts of the insertion only those that the mission's reach: the game runs no other (docs/re/story.md).
	const auto all = scripts(level);
	if (!all) {
		return std::unexpected(all.error());
	}
	const auto run = formats::reached(all->program);
	const auto counts = [&](std::uint32_t script, std::size_t block) { return run.contains({script, block}); };
	for (const std::string &file : files()) {
		if (directoryOf(file) != directoryOf(level) || !file.ends_with("_INS.ZDB")) {
			continue;
		}
		const auto scripts = ofType(file, "ZANM");
		if (!scripts) {
			return std::unexpected(scripts.error());
		}
		for (const auto &script : *scripts) {
			const auto placing = formats::findPlacing(script, name, counts);
			if (!placing || *placing) {
				return placing;
			}
		}
	}
	// None places them: they stay where the insertion's scene leaves them (docs/re/characters.md). Of its own scripts, as files of scenes
	// have scripts of the same names.
	for (const std::string &file : files()) {
		if (directoryOf(file) != directoryOf(level) || !file.ends_with("_INS.ZDB")) {
			continue;
		}
		const auto scripts = ofType(file, "ZANM");
		if (!scripts) {
			return std::unexpected(scripts.error());
		}
		for (const auto &script : *scripts) {
			const auto program = formats::readProgram(script, *game_.readers.commands);
			if (!program) {
				return std::unexpected(program.error());
			}
			if (const auto end = formats::sceneEnd(*program, run, name)) {
				return end;
			}
		}
	}
	return std::nullopt;
}

std::expected<std::map<std::uint32_t, std::array<float, 3>>, Error> Library::places(const std::string &file, std::size_t index) {
	const auto data = read(file, index);
	const auto parts = data ? formats::parseParts(*data) : std::unexpected(data.error());
	auto level = parts ? game_.readers.level->read(*data, *parts, {}, {}) : std::unexpected(parts.error());
	if (!level) {
		return std::unexpected(level.error());
	}
	if (!*level) {
		return std::unexpected(Error{ErrorCode::Unsupported, file + ": no level"});
	}
	return std::move((*level)->places);
}

std::vector<Library::Prop> Library::props(const std::string &level) {
	std::vector<Prop> out;
	std::set<std::uint32_t> known;
	for (const std::string &file : files()) {
		const auto infos = directoryOf(file) == directoryOf(level) && file != level ? entries(file) : std::unexpected(Error{});
		// Those of scenes have no mission.
		if (!infos || !std::ranges::contains(*infos, "ASST", &EntryInfo::type) || std::ranges::contains(*infos, "MISN", &EntryInfo::type)) {
			continue;
		}
		for (const EntryInfo &info : *infos) {
			const auto data = info.type == "ASST" ? read(file, info.index) : std::unexpected(Error{});
			const auto parts = data ? formats::parseParts(*data) : std::unexpected(data.error());
			auto things = parts ? formats::parseAssemblies(*data, *parts) : std::unexpected(parts.error());
			// More than one is not known how to tell apart.
			if (!things || things->size() != 1 || !known.insert(things->front().nodes.front().hash).second) {
				continue;
			}
			auto asset = load(file, info.index);
			if (!asset || asset->pieces.empty()) {
				continue;
			}
			Prop prop{std::move(*asset), std::move(things->front()), {}};
			for (const Piece &piece : prop.asset.pieces) {
				const auto has = std::ranges::find_if(prop.thing.nodes, [&](const formats::Assembly::Node &one) { return std::ranges::contains(one.meshes, piece.offset); });
				prop.nodes.push_back(static_cast<std::size_t>(has - prop.thing.nodes.begin()));
			}
			if (std::ranges::all_of(prop.nodes, [&](std::size_t node) { return node < prop.thing.nodes.size(); })) {
				out.push_back(std::move(prop));
			}
		}
	}
	return out;
}

std::expected<std::map<std::uint32_t, formats::Apart>, Error> Library::apart(const std::string &file, std::size_t index, const std::set<std::uint32_t> &nodes) {
	const auto data = read(file, index);
	const auto parts = data ? formats::parseParts(*data) : std::unexpected(data.error());
	std::map<std::string, int> refused;
	auto level = parts ? game_.readers.level->read(*data, *parts, hiddenAtStart(file, refused), nodes) : std::unexpected(parts.error());
	if (!level) {
		return std::unexpected(level.error());
	}
	return *level ? std::move((*level)->apart) : std::map<std::uint32_t, formats::Apart>{};
}

std::expected<std::vector<formats::CollisionPolygon>, Error> Library::collision(const std::string &file, std::size_t index, const std::set<std::uint32_t> &apart) {
	const auto data = read(file, index);
	if (!data) {
		return std::unexpected(data.error());
	}
	const auto parts = formats::parseParts(*data);
	if (!parts) {
		return std::unexpected(parts.error());
	}
	std::map<std::string, int> refused;
	auto polygons = formats::parseCollision(*data, *parts, hiddenAtStart(file, refused), apart);
	const auto through = walkedThrough();
	if (!polygons || !through) {
		return std::unexpected(!polygons ? polygons.error() : through.error());
	}
	for (formats::CollisionPolygon &polygon : *polygons) {
		polygon.walkedThrough |= through->contains(polygon.material);
	}
	return polygons;
}

std::expected<std::set<std::uint32_t>, Error> Library::walkedThrough() {
	const std::string end = "/" + game_.files.global;
	const auto all = files();
	const auto global = std::ranges::find_if(all, [&](const std::string &file) { return file.ends_with(end); });
	const auto materials = global != all.end() ? ofType(*global, "MATL") : std::unexpected(Error{});
	if (!materials || materials->empty()) {
		return std::unexpected(Error{ErrorCode::Unsupported, game_.files.global + ": no materials, so not which are walked through"});
	}
	return formats::parseWalkedThrough(materials->front());
}

std::expected<std::string, Error> Library::discId() { return vfs::discId(*tree_); }

const formats::Animations &Library::animations() {
	if (!animations_) {
		animations_.emplace();
		for (const std::string &file : formats::boundClipFiles(files())) {
			formats::FileSource source(*tree_, *tree_->find(file));
			const auto zdb = formats::Zdb::open(source);
			for (const formats::ZdbEntry &entry : zdb ? zdb->entries() : std::vector<formats::ZdbEntry>{}) {
				const auto data = entry.typeName() == "BONE" && !entry.dependency ? zdb->load(entry) : std::unexpected(Error{});
				auto read = data ? formats::parseAnimations(*data) : std::unexpected(Error{});
				if (!read) {
					continue;
				}
				// Places of clips count from the start of their own entry.
				for (formats::Blend &blend : read->blends) {
					for (formats::Blend::Part &part : blend.parts) {
						part.clip += animations_->clips.size();
					}
				}
				std::ranges::move(read->clips, std::back_inserter(animations_->clips));
				std::ranges::move(read->blends, std::back_inserter(animations_->blends));
			}
		}
	}
	return *animations_;
}

std::optional<std::size_t> Library::clipOf(std::uint32_t number) { return formats::clipOf(animations(), number); }

std::optional<std::size_t> Library::blendOf(std::uint32_t number) {
	const auto &all = animations().blends;
	const auto found = std::ranges::find(all, number, &formats::Blend::number);
	return found == all.end() ? std::nullopt : std::optional(static_cast<std::size_t>(found - all.begin()));
}

const std::expected<formats::AnimationSet, Error> &Library::animationSet() {
	if (animationSet_) {
		return *animationSet_;
	}
	for (const std::string &file : files()) {
		formats::FileSource source(*tree_, *tree_->find(file));
		const auto zdb = formats::Zdb::open(source);
		for (const formats::ZdbEntry &entry : zdb ? zdb->entries() : std::vector<formats::ZdbEntry>{}) {
			if (entry.typeName() == "ANMS" && !entry.dependency) {
				const auto data = zdb->load(entry);
				return animationSet_.emplace(data ? formats::parseAnimationSet(*data) : std::unexpected(data.error()));
			}
		}
	}
	return animationSet_.emplace(std::unexpected(Error{disc::ErrorCode::Unsupported, "no ANMS entry on the disc"}));
}

std::set<std::uint32_t> Library::hiddenAtStart(const std::string &file, std::map<std::string, int> &refused) {
	std::set<std::uint32_t> out;
	for (const std::string &candidate : files()) {
		if (directoryOf(candidate) != directoryOf(file)) {
			continue;
		}
		formats::FileSource source(*tree_, *tree_->find(candidate));
		const auto zdb = formats::Zdb::open(source);
		if (!zdb) {
			++refused[zdb.error().message];
			continue;
		}
		for (const formats::ZdbEntry &entry : zdb->entries()) {
			if (entry.typeName() != "ACTN" || entry.dependency) {
				continue;
			}
			const auto data = zdb->load(entry);
			const auto hidden = data ? formats::parseHiddenAtStart(*data) : std::unexpected(data.error());
			if (hidden) {
				out.insert(hidden->begin(), hidden->end());
			} else {
				++refused[hidden.error().message];
			}
		}
	}
	return out;
}

const std::pair<std::string, formats::Universe> *Library::universeFor(const std::string &file) {
	if (!universes_) {
		universes_.emplace();
		for (const std::string &candidate : files()) {
			formats::FileSource source(*tree_, *tree_->find(candidate));
			const auto zdb = formats::Zdb::open(source);
			if (!zdb) {
				continue;
			}
			for (const formats::ZdbEntry &entry : zdb->entries()) {
				const auto data = entry.typeName() == "UNIV" && !entry.dependency ? zdb->load(entry) : std::unexpected(Error{});
				if (const auto universe = data ? formats::parseUniverse(*data) : std::unexpected(Error{})) {
					universes_->emplace_back(candidate, *universe);
				}
			}
		}
	}
	for (const auto &universe : *universes_) {
		if (directoryOf(universe.first) == directoryOf(file)) {
			return &universe;
		}
	}
	return universes_->empty() ? nullptr : &universes_->front();
}

std::optional<std::vector<std::byte>> Library::find(std::uint32_t hash, const Records &here, const std::string &file) {
	if (const auto it = here.find(hash); it != here.end()) {
		return it->second;
	}
	if (!fileRecords_.contains(file)) {
		Records all;
		const auto infos = entries(file);
		for (const EntryInfo &info : infos ? *infos : std::vector<EntryInfo>{}) {
			if (const auto data = read(file, info.index)) {
				all.merge(recordsOf(*data));
			}
		}
		fileRecords_.clear();  // one file at a time: this holds whole images
		fileRecords_.emplace(file, std::move(all));
	}
	if (const auto it = fileRecords_[file].find(hash); it != fileRecords_[file].end()) {
		return it->second;
	}
	const auto place = discIndex().find(hash);
	if (place == discIndex().end()) {
		return std::nullopt;
	}
	const auto data = read(place->second.file, place->second.index);
	Records there = data ? recordsOf(*data) : Records{};
	const auto it = there.find(hash);
	return it == there.end() ? std::nullopt : std::optional(std::move(it->second));
}

std::expected<Asset, Error> Library::load(const std::string &file, std::size_t index, std::optional<std::size_t> wanted, bool atStart, const std::set<std::uint32_t> &apart) {
	const auto data = read(file, index);
	const auto parts = data ? formats::parseParts(*data) : std::unexpected(data.error());
	if (!parts) {
		return std::unexpected(parts.error());
	}
	Asset asset;
	auto level = game_.readers.level->read(*data, *parts, {}, {});
	if (level && *level) {
		level = game_.readers.level->read(*data, *parts, atStart ? hiddenAtStart(file, asset.refused) : std::set<std::uint32_t>{}, apart);
	}
	if (!level) {
		return std::unexpected(level.error());
	}
	std::map<std::size_t, std::size_t> sizes;  // of meshes, by offset
	std::vector<std::size_t> order;
	for (const formats::Part &part : *parts) {
		for (const formats::ObjectRange &range : part.meshes) {
			sizes.emplace(range.offset, range.size);
			order.push_back(range.offset);
		}
	}
	asset.meshes = order.size();
	// The game lights what is not part of a level.
	const auto *universe = *level ? nullptr : universeFor(file);
	asset.lights = universe != nullptr ? universe->first : "";
	if (universe != nullptr) {
		asset.universe = universe->second;
	}
	const auto add = [&](std::size_t offset, const formats::Placement *placement) {
		const auto object = std::span<const std::byte>(*data).subspan(offset, sizes.at(offset));
		auto mesh = game_.readers.mesh->read(object);
		if (mesh) {
			for (const formats::Part &part : *parts) {
				formats::applyScrolls(*mesh, part.scrolls);
			}
		}
		if (!mesh) {
			++asset.refused[mesh.error().message];
		} else if (placement != nullptr) {
			convert::append(asset.model, object, *mesh, *placement);
		} else if (*level) {
			convert::append(asset.model, object, *mesh);
		} else {
			auto skeleton = formats::findSkeleton(*data, *parts, offset);
			if (!skeleton) {
				++asset.refused[skeleton.error().message];
				skeleton = std::nullopt;
			}
			convert::append(asset.model, object, *mesh, universe != nullptr ? &universe->second : nullptr);
			asset.pieces.push_back({{object.begin(), object.end()}, *mesh, *skeleton, {}, offset});
		}
	};
	const auto addObjects = [&](const std::vector<formats::Placement> &objects) {
		for (const formats::Placement &object : objects) {
			const std::size_t first = asset.model.batches.size();
			add(object.mesh, &object);
			for (std::size_t k = first; k < asset.model.batches.size(); ++k) {
				asset.model.batches[k].below = object.below;
			}
		}
	};
	if (wanted) {
		if (*wanted < order.size()) {
			add(order[*wanted], nullptr);
		}
	} else if (*level) {
		for (std::size_t i = 0; i < (*level)->order.size(); ++i) {
			if (i == (*level)->far) {
				addObjects((*level)->earlyObjects);
			}
			const formats::Step &step = (*level)->order[i];
			if (step.placed) {
				const formats::Placement &placement = (*level)->placements[step.index];
				add(placement.mesh, &placement);
			} else {
				const std::size_t first = asset.model.batches.size();
				add((*level)->meshes[step.index], nullptr);
				for (std::size_t k = first; k < asset.model.batches.size(); ++k) {
					asset.model.batches[k].listed = true;
				}
			}
		}
		if ((*level)->far == (*level)->order.size()) {
			addObjects((*level)->earlyObjects);
		}
		addObjects((*level)->objects);
		if (const auto *there = universeFor(file); there != nullptr && directoryOf(there->first) == directoryOf(file)) {
			asset.fog = there->second.fog;
		}
		asset.placements = (*level)->placements.size();
		asset.objects = (*level)->earlyObjects.size() + (*level)->objects.size();
		asset.hidden = (*level)->hidden;
		asset.apart = std::move((*level)->apart);
	} else {
		for (const std::size_t offset : order) {
			add(offset, nullptr);
		}
	}
	addTextures(asset, recordsOf(*data), file);
	return asset;
}

void Library::addTextures(Asset &asset, const Records &here, const std::string &file) {
	std::set<std::uint32_t> missing;
	for (const convert::Model::Batch &batch : asset.model.batches) {
		const std::uint32_t hash = batch.material.texture;
		if (hash == 0 || asset.textures.contains(hash) || missing.contains(hash)) {
			continue;
		}
		const auto record = find(hash, here, file);
		const auto texture = record ? formats::parseTexture(*record) : std::unexpected(Error{ErrorCode::OutOfRange, "texture is not on the disc"});
		auto picture = texture ? convert::convertTexture(store_, *record) : std::unexpected(texture.error());
		if (!picture) {
			++asset.refused[picture.error().message];
			missing.insert(hash);
			continue;
		}
		asset.textures.emplace(hash, Texture{std::move(*picture), texture->blend, texture->translucent, texture->clamped});
	}
	asset.missingTextures = missing.size();
}

}  // namespace socom::assets
