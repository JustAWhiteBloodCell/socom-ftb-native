#include "formats/level.h"

#include <algorithm>
#include <ranges>
#include <set>
#include <string>

#include "formats/node.h"

namespace socom::formats {

namespace {

constexpr std::size_t kParent = 0x58;  // as much as is read of the world's parent
constexpr std::size_t kNode = node::kSize;
constexpr std::size_t kMaxDepth = 64;  // the disc has 8
constexpr std::size_t kTable = 0x160;
constexpr std::size_t kEarlyList = 0x110;  // of the world
constexpr std::size_t kMaxRegions = 64;
constexpr std::size_t kRegionHeader = 0x40;
constexpr std::size_t kCell = 24;
constexpr std::size_t kPlacement = 0x60;
constexpr std::size_t kAlign = 16;
constexpr std::array<std::uint8_t, 4> kWhite{255, 255, 255, 255};  // multiplies nothing

using node::fits;
using node::isPlacement;
using node::kIdentity;
using node::Matrix;
using node::multiply;
using node::readList;
using node::readMatrix;

Error corrupt(const std::string &what) { return Error{ErrorCode::Corrupt, "level: " + what}; }

std::uint32_t le16(std::span<const std::byte> bytes, std::size_t at) {
	return std::to_integer<std::uint32_t>(bytes[at]) | std::to_integer<std::uint32_t>(bytes[at + 1]) << 8;
}

std::array<std::uint8_t, 4> readColor(std::span<const std::byte> bytes, std::size_t at) {
	const std::uint32_t color = le32(bytes, at);
	return {static_cast<std::uint8_t>(color >> 16), static_cast<std::uint8_t>(color >> 8), static_cast<std::uint8_t>(color),
			static_cast<std::uint8_t>(color >> 24)};
}

// Reads the nodes below the world. Fireteam Bravo 1's nodes have no color (docs/re/levels.md), so theirs leave the
// vertex colors as they are.
std::expected<void, Error> readNodes(std::span<const std::byte> entry, std::size_t world, const std::set<std::size_t> &known,
									const std::set<std::uint32_t> &hide, const std::set<std::uint32_t> &apart, bool colored, Level &level) {
	struct Pending {
		std::size_t node;
		std::size_t depth;
		Matrix parent;
		bool shown;
		bool early;
		node::Below below;
	};
	const auto top = readList(entry, world + 0x50);
	const auto early = readList(entry, world + kEarlyList);
	if (!top || !early) {
		return std::unexpected(!top ? top.error() : early.error());
	}
	std::vector<Pending> pending;
	// Backwards, so that they come off in the file's order.
	for (const std::size_t node : *top | std::views::reverse) {
		pending.push_back({node, 1, kIdentity, true, std::ranges::contains(*early, node), {}});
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
		const Matrix local = readMatrix(entry, now.node + node::kMatrix);
		if (!isPlacement(local)) {
			return std::unexpected(corrupt("node matrix"));
		}
		const auto children = readList(entry, now.node + node::kChildren);
		const auto meshes = readList(entry, now.node + node::kMeshes);
		if (!children || !meshes) {
			return std::unexpected(!children ? children.error() : meshes.error());
		}
		const Matrix matrix = multiply(local, now.parent);
		level.places.try_emplace(le32(entry, now.node + node::kHash), std::array{matrix[12], matrix[13], matrix[14]});
		const std::uint32_t hash = le32(entry, now.node + node::kHash);
		const node::Below below = node::belowOf(apart, hash, now.below);
		// Nothing that is asked for has the hash 0 or is a whole above another of its name.
		const bool asked = below.id != now.below.id || (below.id != 0 && below.id == hash);
		const bool own = (le32(entry, now.node + 0x98) & 1) != 0 && !hide.contains(hash), shown = now.shown && (own || asked);
		if (asked) {
			const auto frame = [](const Matrix &m) {
				const auto row = [&](std::size_t i) { return std::array{m[i], m[i + 1], m[i + 2]}; };
				return Frame{row(12), row(0), row(4), row(8)};
			};
			const auto [there, first] = level.apart.try_emplace(below.id, Apart{now.below.id, own, frame(matrix), frame(now.parent)});
			there->second.alone = there->second.alone && first;
		}
		for (const std::size_t mesh : *meshes) {
			if (!known.contains(mesh)) {
				return std::unexpected(corrupt("not a mesh of the part"));
			}
			if (level.objects.size() + level.earlyObjects.size() + level.hidden > entry.size() / kNode) {
				return std::unexpected(corrupt("more objects than nodes"));
			}
			if (shown) {
				(now.early ? level.earlyObjects : level.objects).push_back({matrix, mesh, colored ? readColor(entry, now.node + 0xD0) : kWhite, below.id});
			} else {
				++level.hidden;
			}
		}
		for (const std::size_t child : *children | std::views::reverse) {
			pending.push_back({child, now.depth + 1, matrix, shown, now.early, below});
		}
		if (pending.size() > entry.size() / 4) {
			return std::unexpected(corrupt("node tree"));
		}
	}
	return {};
}

struct Cell {
	std::size_t firstMesh;
	std::size_t meshes;
	std::size_t firstPlacement;
	std::size_t placements;
	std::array<std::size_t, 4> children;  // how many cells farther on, or 0
};

// Adds what a region draws in the order of its tree of cells. False if they are not a tree in file order, parents first.
bool addOrder(const std::vector<Cell> &cells, Level &level) {
	struct Open {
		std::size_t cell;
		std::size_t next;  // child to look at
	};
	std::vector<Open> open;
	std::size_t entered = 0;
	const auto enter = [&](std::size_t i) {
		if (i != entered || i >= cells.size()) {
			return false;
		}
		++entered;
		open.push_back({i, 0});
		for (std::size_t k = 0; k < cells[i].meshes; ++k) {
			level.order.push_back({false, level.meshes.size() + cells[i].firstMesh + k});
		}
		return true;
	};
	if (!cells.empty() && !enter(0)) {
		return false;
	}
	while (!open.empty()) {
		const Cell &cell = cells[open.back().cell];
		if (open.back().next < cell.children.size()) {
			const std::size_t step = cell.children[open.back().next++];
			if (step != 0 && !enter(open.back().cell + step)) {
				return false;
			}
			continue;
		}
		for (std::size_t k = 0; k < cell.placements; ++k) {
			level.order.push_back({true, level.placements.size() + cell.firstPlacement + k});
		}
		open.pop_back();
	}
	return entered == cells.size();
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
	std::vector<Cell> read;
	for (std::size_t i = 0; i < cells; ++i) {
		const std::size_t cell = region + kRegionHeader + kCell * i;
		Cell now{.firstMesh = meshCount, .meshes = le16(entry, cell + 20) & 0xFF, .firstPlacement = placementCount, .placements = le16(entry, cell + 12), .children = {}};
		// The ranges must use up both lists in order. Otherwise they do not mean what is thought here.
		if ((now.meshes != 0 && le16(entry, cell) != meshCount) || (now.placements != 0 && le16(entry, cell + 16) != placementCount)) {
			return std::unexpected(corrupt("cell ranges"));
		}
		for (std::size_t k = 0; k < now.children.size(); ++k) {
			now.children[k] = le16(entry, cell + 4 + 2 * k);
		}
		meshCount += now.meshes;
		placementCount += now.placements;
		// Checked here too, so that a hostile region cannot make a long list before it is refused.
		if (meshCount > room / 4 || placementCount > room / kPlacement) {
			return std::unexpected(corrupt("region outside its place"));
		}
		read.push_back(now);
	}
	if (!addOrder(read, level)) {
		return std::unexpected(corrupt("cell tree"));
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
		placement.cut = (le32(entry, where + 0x4C) & 4) != 0;
		level.placements.push_back(placement);
	}
	return {};
}

}  // namespace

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

namespace {

// The world of an entry and its part, and the meshes of that part, which nodes and regions may name. Nothing if no part has one.
struct World {
	std::size_t offset = 0, part = 0;
	std::set<std::size_t> known;
};

std::expected<std::optional<World>, Error> worldOf(std::span<const std::byte> entry, const std::vector<Part> &parts) {
	std::optional<World> out;
	for (std::size_t p = 0; p < parts.size(); ++p) {
		const auto world = findWorld(entry, parts[p]);
		if (!world) {
			continue;
		}
		if (out) {
			return std::unexpected(corrupt("two worlds"));
		}
		if (!fits(entry, *world, kTable)) {
			return std::unexpected(corrupt("world outside the entry"));
		}
		out = World{*world, p, {}};
		for (const ObjectRange &range : parts[p].meshes) {
			out->known.insert(range.offset);
		}
	}
	return out;
}

}  // namespace

std::expected<std::optional<Level>, Error> parseLevelNodes(std::span<const std::byte> entry, const std::vector<Part> &parts, const std::set<std::uint32_t> &hide,
															const std::set<std::uint32_t> &apart) {
	const auto world = worldOf(entry, parts);
	if (!world || !*world) {
		return world ? std::expected<std::optional<Level>, Error>(std::nullopt) : std::unexpected(world.error());
	}
	std::optional<Level> level{Level{}};
	level->part = (*world)->part;
	if (auto done = readNodes(entry, (*world)->offset, (*world)->known, hide, apart, false, *level); !done) {
		return std::unexpected(done.error());
	}
	return level;
}

std::expected<std::optional<Level>, Error> parseLevel(std::span<const std::byte> entry, const std::vector<Part> &parts,
													   const std::set<std::uint32_t> &hide, const std::set<std::uint32_t> &apart) {
	const auto found = worldOf(entry, parts);
	if (!found || !*found) {
		return found ? std::expected<std::optional<Level>, Error>(std::nullopt) : std::unexpected(found.error());
	}
	const World &world = **found;
	std::optional<Level> level{Level{}};
	level->part = world.part;
	level->regions = le32(entry, world.offset + 0x158);
	if (level->regions > kMaxRegions || !fits(entry, world.offset + kTable, 4 * level->regions)) {
		return std::unexpected(corrupt("region count"));
	}
	// A region ends by the start of the next one, which also keeps hostile ones from sharing their bytes.
	std::vector<std::size_t> starts;
	for (std::size_t i = 0; i < level->regions; ++i) {
		const std::size_t start = world.offset + le32(entry, world.offset + kTable + 4 * i);
		if (start % kAlign != 0 || start >= entry.size() || (!starts.empty() && start <= starts.back())) {
			return std::unexpected(corrupt("region order"));
		}
		starts.push_back(start);
	}
	starts.push_back(entry.size());
	for (std::size_t i = 0; i + 1 < starts.size(); ++i) {
		if (auto done = readRegion(entry, starts[i], starts[i + 1], world.known, *level); !done) {
			return std::unexpected(done.error());
		}
		// The regions with the flag come first.
		if ((le32(entry, starts[i]) & 4) != 0) {
			level->far = level->order.size();
		}
	}
	if (auto done = readNodes(entry, world.offset, world.known, hide, apart, true, *level); !done) {
		return std::unexpected(done.error());
	}
	return level;
}

}  // namespace socom::formats
