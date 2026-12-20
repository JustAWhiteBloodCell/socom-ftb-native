#include "formats/collision.h"

#include <cmath>
#include <ranges>
#include <string>

#include "formats/level.h"
#include "formats/node.h"

namespace socom::formats {

namespace {

constexpr std::size_t kMaxDepth = 64;
constexpr std::size_t kPolygons = 0x60;   // of a node
constexpr std::size_t kPrototype = 0x88;
constexpr std::size_t kPolygon = 0x18;
constexpr std::size_t kCorner = 16;
// FTB2 has 3 to 8 and FTB1 one of 11 (docs/re/gameplay-collision.md); the count's 8 bits are the only limit, as each is bounds-checked.
constexpr std::size_t kMinCorners = 3;
constexpr std::size_t kMaterial = 0x5C;  // a record of MATL
constexpr std::size_t kPassed = 0x54, kWalked = 0x58;

using node::Matrix;

Error corrupt(const std::string &what) { return Error{ErrorCode::Corrupt, "collision: " + what}; }

class Reader {
public:
	Reader(std::span<const std::byte> entry, const std::set<std::uint32_t> &hide, const std::set<std::uint32_t> &apart) : entry_(entry), hide_(hide), apart_(apart), budget_(entry.size()) {}

	// Reads a node and what is below it. ownMatrix: whether the matrix of the first node counts.
	std::expected<void, Error> readTree(std::size_t first, const Matrix &parent, bool ownMatrix, bool prototypes, node::Below above = {}) {
		struct Pending {
			std::size_t node;
			std::size_t depth;
			Matrix parent;
			node::Below below;
		};
		std::vector<Pending> pending{{first, 0, parent, above}};
		std::set<std::size_t> seen;
		while (!pending.empty()) {
			const Pending now = pending.back();
			pending.pop_back();
			if (!node::fits(entry_, now.node, node::kSize)) {
				return std::unexpected(corrupt("node outside the entry"));
			}
			if (!seen.insert(now.node).second || now.depth > kMaxDepth || !spend(node::kSize / 4)) {
				return std::unexpected(corrupt("node tree"));
			}
			const std::uint32_t hash = le32(entry_, now.node + node::kHash);
			const node::Below below = node::belowOf(apart_, hash, now.below);
			if (hide_.contains(hash) && below.id == now.below.id && below.id != hash) {
				continue;
			}
			Matrix matrix = now.parent;
			if (now.depth > 0 || ownMatrix) {
				const Matrix own = node::readMatrix(entry_, now.node + node::kMatrix);
				if (!node::isPlacement(own)) {
					return std::unexpected(corrupt("node matrix"));
				}
				matrix = node::multiply(own, now.parent);
			}
			if (auto done = readPolygons(now.node, matrix, below.id); !done) {
				return done;
			}
			const std::size_t prototype = prototypes ? le32(entry_, now.node + kPrototype) : 0;
			if (prototype != 0) {
				if (auto done = readTree(prototype, matrix, false, false, below); !done) {
					return done;
				}
			}
			const auto children = node::readList(entry_, now.node + node::kChildren);
			if (!children) {
				return std::unexpected(children.error());
			}
			if (children->size() > entry_.size() / 4 || !spend(4 * children->size())) {
				return std::unexpected(corrupt("node tree"));
			}
			for (const std::size_t child : *children | std::views::reverse) {
				pending.push_back({child, now.depth + 1, matrix, below});
			}
		}
		return {};
	}

	std::vector<CollisionPolygon> polygons;

private:
	// Bytes of the entry that are read. Hostile nodes could share polygons and prototypes, and so ask for far more
	// memory than the entry has; a few times its size is enough for every level there is.
	bool spend(std::size_t bytes) {
		const std::size_t part = bytes / kShare + 1;
		if (part > budget_) {
			return false;
		}
		budget_ -= part;
		return true;
	}

	std::expected<void, Error> readPolygons(std::size_t node, const Matrix &m, std::uint32_t below) {
		const auto list = node::readList(entry_, node + kPolygons);
		if (!list) {
			return std::unexpected(list.error());
		}
		for (const std::size_t polygon : *list) {
			if (!node::fits(entry_, polygon, kPolygon)) {
				return std::unexpected(corrupt("polygon outside the entry"));
			}
			const std::uint32_t word = le32(entry_, polygon + 0xC);
			const std::size_t count = word >> 2 & 0xFF, at = le32(entry_, polygon + 0x14);
			if (count < kMinCorners || !node::fits(entry_, at, kCorner * count)) {
				return std::unexpected(corrupt("corners"));
			}
			if (!spend(kPolygon + kCorner * count)) {
				return std::unexpected(corrupt("polygons shared by nodes"));
			}
			CollisionPolygon out{{}, word >> 10 & 0xFF, below, static_cast<std::uint8_t>(word >> 27), (word >> 19 & 1) != 0};
			for (std::size_t i = 0; i < count; ++i) {
				std::array<float, 3> own{}, placed{};
				for (std::size_t k = 0; k < 3; ++k) {
					own[k] = std::bit_cast<float>(le32(entry_, at + kCorner * i + 4 * k));
				}
				for (std::size_t k = 0; k < 3; ++k) {
					placed[k] = own[0] * m[k] + own[1] * m[4 + k] + own[2] * m[8 + k] + m[12 + k];
					// Far outside every level; nothing can be worked out with such numbers.
					if (!std::isfinite(placed[k]) || std::abs(placed[k]) > kFar) {
						return std::unexpected(corrupt("corner"));
					}
				}
				out.corners.push_back(placed);
			}
			polygons.push_back(std::move(out));
		}
		return {};
	}

	static constexpr std::size_t kShare = 4;
	static constexpr float kFar = 1e6f;

	std::span<const std::byte> entry_;
	const std::set<std::uint32_t> &hide_, &apart_;
	std::size_t budget_;
};

}  // namespace

std::expected<std::vector<CollisionPolygon>, Error> parseCollision(std::span<const std::byte> entry, const std::vector<Part> &parts,
																   const std::set<std::uint32_t> &hide, const std::set<std::uint32_t> &apart) {
	Reader reader(entry, hide, apart);
	for (const Part &part : parts) {
		if (const auto world = findWorld(entry, part)) {
			if (auto done = reader.readTree(*world, node::kIdentity, true, true); !done) {
				return std::unexpected(done.error());
			}
		}
	}
	return std::move(reader.polygons);
}

std::expected<std::set<std::uint32_t>, Error> parseWalkedThrough(std::span<const std::byte> materials) {
	if (!node::fits(materials, 0x1C, 4)) {
		return std::unexpected(corrupt("materials shorter than their header"));
	}
	const std::size_t begin = le32(materials, 0x1C);
	std::set<std::uint32_t> out;
	// The offsets of the records come right before them.
	std::uint32_t number = 0;
	for (std::size_t at = 0x28; at + 4 <= begin; at += 4, ++number) {
		const std::size_t record = node::fits(materials, at, 4) ? le32(materials, at) : 0;
		if (record != begin + kMaterial * number || !node::fits(materials, record, kMaterial)) {
			return std::unexpected(corrupt("material record"));
		}
		if ((le32(materials, record + kWalked) & 4) != 0 || (le32(materials, record + kPassed) & 1) != 0) {
			out.insert(number);
		}
	}
	return out;
}

}  // namespace socom::formats
