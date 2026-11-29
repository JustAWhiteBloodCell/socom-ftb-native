#include "formats/level.h"

#include <algorithm>
#include <bit>
#include <ranges>
#include <set>
#include <string>

#include "formats/bytes.h"

namespace socom::formats {

namespace {

constexpr std::size_t kParent = 0x58;  // as much as is read of the world's parent
constexpr std::size_t kNode = 0xD4;    // and of a node below it
constexpr std::size_t kMaxDepth = 64;  // the disc has 8
constexpr std::size_t kTable = 0x160;
constexpr std::size_t kMaxRegions = 64;
constexpr std::size_t kRegionHeader = 0x40;
constexpr std::size_t kCell = 24;
constexpr std::size_t kPlacement = 0x60;
constexpr std::size_t kAlign = 16;

using Matrix = std::array<float, 16>;
constexpr Matrix kIdentity{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};

Error corrupt(const std::string &what) { return Error{ErrorCode::Corrupt, "level: " + what}; }

bool fits(std::span<const std::byte> bytes, std::size_t at, std::size_t size) {
	return at <= bytes.size() && size <= bytes.size() - at;
}

std::uint32_t le16(std::span<const std::byte> bytes, std::size_t at) {
	return std::to_integer<std::uint32_t>(bytes[at]) | std::to_integer<std::uint32_t>(bytes[at + 1]) << 8;
}

Matrix readMatrix(std::span<const std::byte> bytes, std::size_t at) {
	Matrix out{};
	for (std::size_t i = 0; i < out.size(); ++i) {
		out[i] = std::bit_cast<float>(le32(bytes, at + 4 * i));
	}
	return out;
}

bool isPlacement(const Matrix &m) { return m[3] == 0 && m[7] == 0 && m[11] == 0 && m[15] == 1; }

// First a, then b.
Matrix multiply(const Matrix &a, const Matrix &b) {
	Matrix out{};
	for (std::size_t row = 0; row < 4; ++row) {
		for (std::size_t column = 0; column < 4; ++column) {
			for (std::size_t k = 0; k < 4; ++k) {
				out[4 * row + column] += a[4 * row + k] * b[4 * k + column];
			}
		}
	}
	return out;
}

std::array<std::uint8_t, 4> readColor(std::span<const std::byte> bytes, std::size_t at) {
	const std::uint32_t color = le32(bytes, at);
	return {static_cast<std::uint8_t>(color >> 16), static_cast<std::uint8_t>(color >> 8), static_cast<std::uint8_t>(color),
			static_cast<std::uint8_t>(color >> 24)};
}

// A node's list of offsets, whose begin and end are stored at `at`.
std::expected<std::vector<std::size_t>, Error> readList(std::span<const std::byte> entry, std::size_t at) {
	const std::size_t begin = le32(entry, at), end = le32(entry, at + 4);
	if (begin > end || end > entry.size() || (end - begin) % 4 != 0) {
		return std::unexpected(corrupt("list of a node"));
	}
	std::vector<std::size_t> out;
	for (std::size_t i = begin; i < end; i += 4) {
		out.push_back(le32(entry, i));
	}
	return out;
}

// Reads the nodes below the world.
std::expected<void, Error> readNodes(std::span<const std::byte> entry, std::size_t world, const std::set<std::size_t> &known,
									const std::set<std::uint32_t> &hide, Level &level) {
	struct Pending {
		std::size_t node;
		std::size_t depth;
		Matrix parent;
		bool shown;
	};
	auto top = readList(entry, world + 0x50);
	if (!top) {
		return std::unexpected(top.error());
	}
	std::vector<Pending> pending;
	// Backwards, so that they come off in the file's order.
	for (const std::size_t node : *top | std::views::reverse) {
		pending.push_back({node, 1, kIdentity, true});
	}
	std::set<std::size_t> seen{world};
	while (!pending.empty()) {
		const Pending now = pending.back();
		pending.pop_back();
		if (!fits(entry, now.node, kNode) || now.node % kAlign != 0) {
			return std::unexpected(corrupt("node outside the entry"));
		}
		// No node has two parents. This also ends a circle.
		if (!seen.insert(now.node).second || now.depth > kMaxDepth) {
			return std::unexpected(corrupt("node tree"));
		}
		const Matrix own = readMatrix(entry, now.node + 0x10);
		if (!isPlacement(own)) {
			return std::unexpected(corrupt("node matrix"));
		}
		const auto children = readList(entry, now.node + 0x50);
		const auto meshes = readList(entry, now.node + 0x9C);
		if (!children || !meshes) {
			return std::unexpected(!children ? children.error() : meshes.error());
		}
		const Matrix matrix = multiply(own, now.parent);
		const bool shown = now.shown && (le32(entry, now.node + 0x98) & 1) != 0 && !hide.contains(le32(entry, now.node + 4));
		for (const std::size_t mesh : *meshes) {
			if (!known.contains(mesh)) {
				return std::unexpected(corrupt("not a mesh of the part"));
			}
			if (level.objects.size() + level.hidden > entry.size() / kNode) {
				return std::unexpected(corrupt("more objects than nodes"));
			}
			if (shown) {
				level.objects.push_back({matrix, mesh, readColor(entry, now.node + 0xD0)});
			} else {
				++level.hidden;
			}
		}
		for (const std::size_t child : *children | std::views::reverse) {
			pending.push_back({child, now.depth + 1, matrix, shown});
		}
		if (pending.size() > entry.size() / 4) {
			return std::unexpected(corrupt("node tree"));
		}
	}
	return {};
}

// The only child of the part's last second-table object, if it has the part's hash.
std::optional<std::size_t> findWorld(std::span<const std::byte> entry, const Part &part) {
	if (part.secondary.empty()) {
		return std::nullopt;
	}
	const std::size_t parent = part.secondary.back().offset;
	if (!fits(entry, parent, kParent)) {
		return std::nullopt;
	}
	const std::size_t begin = le32(entry, parent + 0x50), end = le32(entry, parent + 0x54);
	if (end != begin + 4 || !fits(entry, begin, 4)) {
		return std::nullopt;
	}
	const std::size_t world = le32(entry, begin);
	if (!fits(entry, world, 8) || le32(entry, world + 4) != part.hash) {
		return std::nullopt;
	}
	return world;
}

// Reads one region, which must end by the end of the span.
std::expected<void, Error> readRegion(std::span<const std::byte> entry, std::size_t region, std::size_t end,
									  const std::set<std::size_t> &known, Level &level) {
	if (!fits(entry.first(end), region, kRegionHeader)) {
		return std::unexpected(corrupt("region outside its place"));
	}
	const std::size_t room = end - region;
	const std::size_t meshList = le32(entry, region + 0x24), placements = le32(entry, region + 0x28);
	const std::size_t cellsEnd = meshList != 0 ? meshList : placements;
	if (le32(entry, region + 0x20) != kRegionHeader || cellsEnd < kRegionHeader || cellsEnd > room) {
		return std::unexpected(corrupt("region layout"));
	}
	std::size_t meshCount = 0, placementCount = 0;
	const std::size_t cells = (cellsEnd - kRegionHeader) / kCell;
	for (std::size_t i = 0; i < cells; ++i) {
		const std::size_t cell = region + kRegionHeader + kCell * i;
		const std::size_t cellMeshes = le16(entry, cell + 20) & 0xFF, cellPlacements = le16(entry, cell + 12);
		// The ranges must use up both lists in order. Otherwise they do not mean what is thought here.
		if ((cellMeshes != 0 && le16(entry, cell) != meshCount) || (cellPlacements != 0 && le16(entry, cell + 16) != placementCount)) {
			return std::unexpected(corrupt("cell ranges"));
		}
		meshCount += cellMeshes;
		placementCount += cellPlacements;
	}
	std::size_t at = kRegionHeader + kCell * cells;
	if (meshList != (meshCount == 0 ? 0 : at)) {
		return std::unexpected(corrupt("mesh list position"));
	}
	at = (at + 4 * meshCount + kAlign - 1) / kAlign * kAlign;
	if (placements != (placementCount == 0 ? 0 : at)) {
		return std::unexpected(corrupt("placement position"));
	}
	if (4 * meshCount > room - std::min(room, meshList) || (placementCount != 0 && (at > room || placementCount > (room - at) / kPlacement))) {
		return std::unexpected(corrupt("region outside its place"));
	}
	const auto mesh = [&](std::size_t where) -> std::expected<std::size_t, Error> {
		const std::size_t offset = le32(entry, where);
		return known.contains(offset) ? std::expected<std::size_t, Error>(offset) : std::unexpected(corrupt("not a mesh of the part"));
	};
	for (std::size_t i = 0; i < meshCount; ++i) {
		const auto offset = mesh(region + meshList + 4 * i);
		if (!offset) {
			return std::unexpected(offset.error());
		}
		level.meshes.push_back(*offset);
	}
	for (std::size_t i = 0; i < placementCount; ++i) {
		const std::size_t where = region + at + kPlacement * i;
		const auto offset = mesh(where + 0x40);
		if (!offset) {
			return std::unexpected(offset.error());
		}
		Placement placement{.matrix = readMatrix(entry, where), .mesh = *offset, .color = {}};
		if (!isPlacement(placement.matrix)) {
			return std::unexpected(corrupt("placement matrix"));
		}
		placement.color = readColor(entry, where + 0x44);
		level.placements.push_back(placement);
	}
	return {};
}

}  // namespace

std::expected<std::optional<Level>, Error> parseLevel(std::span<const std::byte> entry, const std::vector<Part> &parts,
													   const std::set<std::uint32_t> &hide) {
	std::optional<Level> level;
	for (std::size_t p = 0; p < parts.size(); ++p) {
		const auto world = findWorld(entry, parts[p]);
		if (!world) {
			continue;
		}
		if (level) {
			return std::unexpected(corrupt("two worlds"));
		}
		level.emplace();
		level->part = p;
		if (!fits(entry, *world, kTable)) {
			return std::unexpected(corrupt("world outside the entry"));
		}
		level->regions = le32(entry, *world + 0x158);
		if (level->regions > kMaxRegions || !fits(entry, *world + kTable, 4 * level->regions)) {
			return std::unexpected(corrupt("region count"));
		}
		std::set<std::size_t> known;
		for (const ObjectRange &range : parts[p].meshes) {
			known.insert(range.offset);
		}
		// A region ends by the start of the next one, which also keeps hostile ones from sharing their bytes.
		std::vector<std::size_t> starts;
		for (std::size_t i = 0; i < level->regions; ++i) {
			const std::size_t start = *world + le32(entry, *world + kTable + 4 * i);
			if (start % kAlign != 0 || start >= entry.size() || (!starts.empty() && start <= starts.back())) {
				return std::unexpected(corrupt("region order"));
			}
			starts.push_back(start);
		}
		starts.push_back(entry.size());
		for (std::size_t i = 0; i + 1 < starts.size(); ++i) {
			if (auto done = readRegion(entry, starts[i], starts[i + 1], known, *level); !done) {
				return std::unexpected(done.error());
			}
		}
		if (auto done = readNodes(entry, *world, known, hide, *level); !done) {
			return std::unexpected(done.error());
		}
	}
	return level;
}

}  // namespace socom::formats
