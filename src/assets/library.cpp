#include "assets/library.h"

#include <algorithm>
#include <iterator>
#include <set>

#include "formats/bytes.h"
#include "formats/actions.h"
#include "formats/parts.h"

namespace socom::assets {

namespace {

bool holdsModels(const formats::ZdbEntry &entry) {
	return !entry.dependency && (entry.typeName() == "ASST" || entry.typeName() == "ISLE");
}

std::string directoryOf(const std::string &path) { return path.substr(0, path.rfind('/') + 1); }

}  // namespace

std::expected<std::unique_ptr<Library>, Error> Library::open(const std::string &image, cache::Store store) {
	auto disc = disc::openDisc(image);
	auto tree = disc ? vfs::IsoTree::open(std::move(*disc)) : std::unexpected(disc.error());
	if (!tree) {
		return std::unexpected(tree.error());
	}
	store.prune({{convert::kTextureConverter}});
	return std::unique_ptr<Library>(new Library(std::move(*tree), std::move(store)));
}

std::vector<std::string> Library::files() const {
	std::vector<std::string> out;
	for (const auto &[key, entry] : tree_.entries()) {
		if (key.ends_with(".zdb")) {
			out.push_back(entry.path);
		}
	}
	return out;
}

std::expected<std::vector<EntryInfo>, Error> Library::entries(const std::string &file) {
	const vfs::Entry *found = tree_.find(file);
	if (found == nullptr || found->directory) {
		return std::unexpected(Error{ErrorCode::OutOfRange, file + ": no such file on the disc"});
	}
	formats::FileSource source(tree_, *found);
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
	const vfs::Entry *found = tree_.find(file);
	if (found == nullptr || found->directory) {
		return std::unexpected(Error{ErrorCode::OutOfRange, file + ": no such file on the disc"});
	}
	formats::FileSource source(tree_, *found);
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

convert::Model posed(const Asset &asset, std::span<const std::vector<convert::Matrix>> bones) {
	convert::Model model;
	for (std::size_t i = 0; i < asset.pieces.size(); ++i) {
		const Piece &piece = asset.pieces[i];
		convert::append(model, piece.object, piece.mesh, asset.universe ? &*asset.universe : nullptr,
						piece.skeleton && i < bones.size() ? bones[i] : std::vector<convert::Matrix>{});
	}
	return model;
}

std::expected<std::vector<formats::CollisionPolygon>, Error> Library::collision(const std::string &file, std::size_t index) {
	const auto data = read(file, index);
	if (!data) {
		return std::unexpected(data.error());
	}
	const auto parts = formats::parseParts(*data);
	if (!parts) {
		return std::unexpected(parts.error());
	}
	std::map<std::string, int> refused;
	return formats::parseCollision(*data, *parts, hiddenAtStart(file, refused));
}

std::expected<std::string, Error> Library::discId() {
	constexpr std::size_t kMost = 32;
	const vfs::Entry *file = tree_.find("UMD_DATA.BIN");
	if (file == nullptr || file->directory) {
		return std::unexpected(Error{ErrorCode::Unsupported, "no UMD_DATA.BIN, so no disc ID"});
	}
	std::vector<std::byte> bytes(std::min<std::uint64_t>(file->size, kMost));
	if (auto done = tree_.read(*file, 0, bytes); !done) {
		return std::unexpected(done.error());
	}
	std::string id;
	for (const std::byte b : bytes) {
		const char c = static_cast<char>(b);
		if (c == '|') {
			return id;
		}
		if (c <= ' ' || c > '~') {
			break;
		}
		id.push_back(c);
	}
	return std::unexpected(Error{ErrorCode::Corrupt, "UMD_DATA.BIN has no disc ID"});
}

const formats::Animations &Library::animations() {
	if (!animations_) {
		animations_.emplace();
		for (const std::string &file : files()) {
			formats::FileSource source(tree_, *tree_.find(file));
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

std::optional<std::size_t> Library::clipOf(std::uint32_t number) {
	const auto &all = animations().clips;
	const auto found = std::ranges::find_if(all, [number](const formats::Clip &c) { return c.number == number && !c.ofBlend; });
	return found == all.end() ? std::nullopt : std::optional(static_cast<std::size_t>(found - all.begin()));
}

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
		formats::FileSource source(tree_, *tree_.find(file));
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
		formats::FileSource source(tree_, *tree_.find(candidate));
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
			formats::FileSource source(tree_, *tree_.find(candidate));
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

std::expected<Asset, Error> Library::load(const std::string &file, std::size_t index, std::optional<std::size_t> wanted, bool atStart) {
	const auto data = read(file, index);
	const auto parts = data ? formats::parseParts(*data) : std::unexpected(data.error());
	if (!parts) {
		return std::unexpected(parts.error());
	}
	Asset asset;
	auto level = formats::parseLevel(*data, *parts);
	if (level && *level && atStart) {
		level = formats::parseLevel(*data, *parts, hiddenAtStart(file, asset.refused));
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
		auto mesh = formats::parseMesh(object);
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
			asset.pieces.push_back({{object.begin(), object.end()}, *mesh, *skeleton});
		}
	};
	const auto addObjects = [&](const std::vector<formats::Placement> &objects) {
		for (const formats::Placement &object : objects) {
			add(object.mesh, &object);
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
	} else {
		for (const std::size_t offset : order) {
			add(offset, nullptr);
		}
	}
	const Records here = recordsOf(*data);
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
	return asset;
}

}  // namespace socom::assets
