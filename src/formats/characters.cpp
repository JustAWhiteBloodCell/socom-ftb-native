#include "formats/characters.h"

#include <algorithm>
#include <cmath>
#include <set>
#include <string>

namespace socom::formats {

namespace {

constexpr std::size_t kVector = 20;
constexpr std::size_t kType = 0x4D4, kGear = 0x24, kMount = 0x128;
constexpr std::size_t kNamed = 0x1EC, kPoint = 0x20;  // as much as is read of a weapon or attachment
constexpr std::uint32_t kShown = 1;
constexpr std::size_t kMostNodes = 4096;
constexpr float kMostPoints = 10'000;

Error corrupt(const std::string &what) { return Error{ErrorCode::Corrupt, "characters: " + what}; }

std::array<float, 3> floats(std::span<const std::byte> bytes, std::size_t at) {
	return {std::bit_cast<float>(le32(bytes, at)), std::bit_cast<float>(le32(bytes, at + 4)), std::bit_cast<float>(le32(bytes, at + 8))};
}

// A position and angles, if they are sensible.
std::expected<node::Matrix, Error> readPlace(std::span<const std::byte> entry, std::size_t at) {
	const auto position = floats(entry, at), angles = floats(entry, at + 12);
	for (const float value : {position[0], position[1], position[2], angles[0], angles[1], angles[2]}) {
		if (!(std::abs(value) < 1000)) {
			return std::unexpected(corrupt("place"));
		}
	}
	return placeOf(position, angles);
}

// Words between a begin and an end that are stored at `at`.
std::expected<std::vector<std::size_t>, Error> readWords(std::span<const std::byte> entry, std::size_t at) {
	if (!node::fits(entry, at, 8)) {
		return std::unexpected(corrupt("list outside the entry"));
	}
	return node::readList(entry, at);
}

// The same as a vector, which knows its own place.
std::expected<std::vector<std::size_t>, Error> readVector(std::span<const std::byte> entry, std::size_t at) {
	if (!node::fits(entry, at, kVector) || le32(entry, at + 16) != at) {
		return std::unexpected(corrupt("vector"));
	}
	return readWords(entry, at);
}

// Offsets of records that know their own place, which is at `own` in them.
std::expected<void, Error> checkRecords(std::span<const std::byte> entry, const std::vector<std::size_t> &records, std::size_t size, std::size_t own) {
	for (const std::size_t record : records) {
		if (!node::fits(entry, record, size) || le32(entry, record + own) != record) {
			return std::unexpected(corrupt("record"));
		}
	}
	return {};
}

}  // namespace

node::Matrix placeOf(const std::array<float, 3> &position, const std::array<float, 3> &angles) {
	const float cx = std::cos(angles[0]), sx = std::sin(angles[0]), cy = std::cos(angles[1]), sy = std::sin(angles[1]), cz = std::cos(angles[2]), sz = std::sin(angles[2]);
	const node::Matrix x{1, 0, 0, 0, 0, cx, sx, 0, 0, -sx, cx, 0, 0, 0, 0, 1}, y{cy, 0, -sy, 0, 0, 1, 0, 0, sy, 0, cy, 0, 0, 0, 0, 1}, z{cz, sz, 0, 0, -sz, cz, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
	node::Matrix out = node::multiply(node::multiply(x, y), z);
	std::ranges::copy(position, out.begin() + 12);
	return out;
}

namespace {

// Where a game keeps the parts of a character that are read, from its start. docs/re/characters.md, docs/re/missions-ftb1.md
struct TypeLayout {
	std::size_t size, textures, kind, items, worn, whole, armour, concealment;
	std::optional<std::size_t> own;  // where it has its own place, if it is checked
};
constexpr TypeLayout kFtb2Type{kType, 0x2D8, 0x2EC, 0x300, 0x32C, 0x40C, 0x424, 0x3B8, std::nullopt};
constexpr TypeLayout kFtb1Type{0x3C0, 0x26C, 0x280, 0x294, 0x2C0, 0x340, 0x358, 0x338, 0x3BC};

std::expected<void, Error> readTypes(std::span<const std::byte> entry, const std::vector<std::size_t> &types, const TypeLayout &layout, Characters &out) {
	std::size_t listed = 0;
	for (const std::size_t at : types) {
		if (!node::fits(entry, at, layout.size) || (layout.own && le32(entry, at + *layout.own) != at)) {
			return std::unexpected(corrupt("record"));
		}
		const auto textures = readVector(entry, at + layout.textures), items = readVector(entry, at + layout.items), worn = readVector(entry, at + layout.worn);
		const auto kind = readVector(entry, at + layout.kind);
		if (!textures || !items || !worn || !kind || kind->size() > 1 || textures->size() % 2 != 0) {
			return std::unexpected(corrupt("list of a character"));
		}
		// Hostile characters could share lists, and so ask for far more memory than the entry has.
		listed += textures->size() + items->size() + worn->size() + kind->size();
		if (listed > entry.size() / 4) {
			return std::unexpected(corrupt("lists of characters"));
		}
		Characters::Type type{le32(entry, at), le32(entry, at + 4), {}, {}, *worn, {}, {}};
		for (std::size_t i = 0; i < textures->size(); i += 2) {
			type.textures.emplace_back(static_cast<std::uint32_t>((*textures)[i]), static_cast<std::uint32_t>((*textures)[i + 1]));
		}
		for (std::size_t i = 0; i < type.whole.size(); ++i) {
			type.whole[i] = std::bit_cast<float>(le32(entry, at + layout.whole + 4 * i));
			type.armour[i] = std::bit_cast<float>(le32(entry, at + layout.armour + 4 * i));
			if (!(type.whole[i] >= 0 && type.whole[i] <= kMostPoints) || !(type.armour[i] >= 0 && type.armour[i] <= kMostPoints)) {
				return std::unexpected(corrupt("health of a character"));
			}
		}
		constexpr float kMostConcealment = 1000;
		type.concealment = std::bit_cast<float>(le32(entry, at + layout.concealment));
		if (!(type.concealment >= 0 && type.concealment <= kMostConcealment)) {
			return std::unexpected(corrupt("concealment of a character"));
		}
		type.kind = kind->empty() ? 0 : static_cast<std::uint32_t>(kind->front());
		for (const std::size_t item : *items) {
			type.items.push_back(static_cast<std::uint32_t>(item));
		}
		if (std::ranges::any_of(type.gear, [&](std::size_t i) { return i >= out.gear.size(); })) {
			return std::unexpected(corrupt("gear that is not there"));
		}
		out.types.push_back(std::move(type));
	}
	return {};
}

}  // namespace

std::expected<Characters, Error> parseCharacters(std::span<const std::byte> entry) {
	const auto types = readVector(entry, 0x24), gear = readVector(entry, 0x38);
	if (!types || !gear) {
		return std::unexpected(!types ? types.error() : gear.error());
	}
	if (auto done = checkRecords(entry, *gear, kGear, 0x20); !done) {
		return std::unexpected(done.error());
	}
	Characters out;
	for (const std::size_t at : *gear) {
		out.gear.push_back({le32(entry, at + 0xC), le32(entry, at + 0x10), le32(entry, at + 0x14)});
	}
	const std::size_t mounts = le32(entry, 0x60), count = le32(entry, 0x64);
	if (count > entry.size() / kMount || !node::fits(entry, mounts, kMount * count)) {
		return std::unexpected(corrupt("mounts outside the entry"));
	}
	for (std::size_t i = 0; i < count; ++i) {
		const std::size_t at = mounts + kMount * i;
		const auto place = readPlace(entry, at + 0x10);
		if (!place) {
			return std::unexpected(place.error());
		}
		out.mounts.push_back({le32(entry, at), le32(entry, at + 0xC), *place});
	}
	if (auto done = readTypes(entry, *types, kFtb2Type, out); !done) {
		return std::unexpected(done.error());
	}
	return out;
}

std::expected<Characters, Error> Characters4d4::read(std::span<const std::byte> entry) const { return parseCharacters(entry); }

std::expected<Characters, Error> Characters3c0::read(std::span<const std::byte> entry) const {
	constexpr std::size_t kOwnGear = 0x2C;
	const auto types = readVector(entry, 0x18), gear = readVector(entry, 0x2C);
	if (!types || !gear) {
		return std::unexpected(!types ? types.error() : gear.error());
	}
	if (auto done = checkRecords(entry, *gear, kOwnGear, 0x28); !done) {
		return std::unexpected(done.error());
	}
	// A piece of gear has its place on a bone in itself, where FTB2's names a mount: each is given a mount of its own, of its name.
	Characters out;
	for (const std::size_t at : *gear) {
		const auto place = readPlace(entry, at + 0x10);
		if (!place) {
			return std::unexpected(place.error());
		}
		const std::uint32_t name = le32(entry, at + 8);
		out.gear.push_back({name, le32(entry, at + 0xC), name});
		out.mounts.push_back({name, le32(entry, at + 4), *place});
	}
	if (auto done = readTypes(entry, *types, kFtb1Type, out); !done) {
		return std::unexpected(done.error());
	}
	return out;
}

std::expected<Weapons, Error> parseWeapons(std::span<const std::byte> entry) {
	const auto weapons = readWords(entry, 0x64), attachments = readWords(entry, 0x94), others = readWords(entry, 0x84);
	if (!weapons || !attachments || !others) {
		return std::unexpected(!weapons ? weapons.error() : !attachments ? attachments.error() : others.error());
	}
	for (const auto &records : {*weapons, *attachments, *others}) {
		if (auto done = checkRecords(entry, records, kNamed, 0x194); !done) {
			return std::unexpected(done.error());
		}
	}
	Weapons out;
	for (const std::size_t at : *attachments) {
		out.attachments.push_back({le32(entry, at + 0x190), le32(entry, at + 0x19C), le32(entry, at + 0x198)});
	}
	for (const std::size_t at : *others) {
		out.others.push_back({le32(entry, at + 0x190), le32(entry, at + 0x19C), le32(entry, at + 0x198)});
	}
	std::size_t listed = 0;
	for (const std::size_t at : *weapons) {
		const auto points = readWords(entry, at + 0x1E0);
		listed += points ? points->size() : 0;
		if (!points || listed > entry.size() / 4) {
			return std::unexpected(corrupt("points of a weapon"));
		}
		if (auto done = checkRecords(entry, *points, kPoint, 0); !done) {
			return std::unexpected(done.error());
		}
		Weapons::Weapon weapon{le32(entry, at + 0x190), le32(entry, at + 0x1A0), le32(entry, at + 0x1A4), {}, le32(entry, at + 0x198)};
		for (const std::size_t point : *points) {
			const std::size_t number = le32(entry, point + 4);
			const auto place = readPlace(entry, point + 8);
			if (!place || number >= out.attachments.size()) {
				return std::unexpected(corrupt("point of a weapon"));
			}
			weapon.points.push_back({number, *place});
		}
		out.weapons.push_back(std::move(weapon));
	}
	return out;
}

std::expected<std::optional<std::vector<ModelMesh>>, Error> findModel(std::span<const std::byte> entry, const std::vector<Part> &parts, std::uint32_t hash) {
	struct Pending {
		std::size_t at;
		node::Matrix parent;
	};
	for (const Part &part : parts) {
		for (const ObjectRange &range : part.secondary) {
			if (!node::fits(entry, range.offset, node::kSize) || le32(entry, range.offset + node::kHash) != hash) {
				continue;
			}
			std::vector<ModelMesh> out;
			std::vector<Pending> pending{{range.offset, node::kIdentity}};
			// This also ends a circle.
			for (std::size_t seen = 0; !pending.empty(); ++seen) {
				const Pending now = pending.back();
				pending.pop_back();
				if (seen == kMostNodes || pending.size() > kMostNodes) {
					return std::unexpected(corrupt("too many nodes of a model"));
				}
				if (!node::fits(entry, now.at, node::kSize)) {
					return std::unexpected(corrupt("node outside the entry"));
				}
				// The object itself is only copied, shown or not.
				if (now.at != range.offset && (le32(entry, now.at + 0x98) & kShown) == 0) {
					continue;
				}
				const node::Matrix own = now.at == range.offset ? node::kIdentity : node::readMatrix(entry, now.at + node::kMatrix);
				const auto meshes = node::readList(entry, now.at + node::kMeshes), children = node::readList(entry, now.at + node::kChildren);
				if (!meshes || !children || !node::isPlacement(own) || !std::ranges::all_of(own, [](float v) { return std::abs(v) < 1e6f; })) {
					return std::unexpected(corrupt("node of a model"));
				}
				const node::Matrix place = node::multiply(own, now.parent);
				for (const std::size_t mesh : *meshes) {
					out.push_back({mesh, place});
				}
				for (const std::size_t child : *children) {
					pending.push_back({child, place});
				}
				if (out.size() > kMostNodes) {
					return std::unexpected(corrupt("too many meshes of a model"));
				}
			}
			return out;
		}
	}
	return std::nullopt;
}

}  // namespace socom::formats
