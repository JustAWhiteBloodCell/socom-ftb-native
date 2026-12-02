#include "formats/ai_grid.h"

#include <bit>
#include <cmath>
#include <string>

#include "formats/node.h"

namespace socom::formats {

namespace {

disc::Error corrupt(const std::string &what) { return {disc::ErrorCode::Corrupt, "grid of ways: " + what}; }

constexpr std::size_t kMostMaps = 12, kOffsets = 0x0C, kHeader = 0x158, kRow = 12, kWord = 4;
constexpr std::size_t kLayers = 0x110, kRows = 0x150, kLayerCells = 0x64;

// The rows, if they are there. Their indices have to add up to the number of cells.
std::optional<std::vector<AiGrid::Row>> rowsAt(std::span<const std::byte> entry, std::size_t table, std::size_t width, std::size_t depth, std::size_t cells) {
	std::vector<AiGrid::Row> out;
	std::size_t next = 0;
	for (std::size_t i = 0; i < depth; ++i) {
		const std::uint32_t spans = le32(entry, table + kRow * i), index = le32(entry, table + kRow * i + 4);
		const AiGrid::Row row{spans & 0xFFFF, spans >> 16, index};
		if (row.first > row.last || row.last > width || row.index != next) {
			return std::nullopt;
		}
		next += row.last - row.first;
		out.push_back(row);
	}
	return next == cells ? std::optional(std::move(out)) : std::nullopt;
}

}  // namespace

std::optional<std::size_t> AiGrid::Map::indexOf(std::int64_t x, std::int64_t z) const {
	if (z < 0 || z >= static_cast<std::int64_t>(rows.size())) {
		return std::nullopt;
	}
	const Row &row = rows[static_cast<std::size_t>(z)];
	return x < row.first || x >= row.last ? std::nullopt : std::optional(row.index + static_cast<std::size_t>(x - row.first));
}

std::uint8_t AiGrid::Map::at(std::int64_t x, std::int64_t z) const {
	const auto index = indexOf(x, z);
	return index ? cells[*index] : kBlocked;
}

std::uint8_t AiGrid::Map::kindAt(std::int64_t x, std::int64_t z) const {
	const auto index = indexOf(x, z);
	return index ? kinds[*index] : kNoKind;
}

std::optional<std::uint8_t> AiGrid::Map::shadeAt(std::int64_t x, std::int64_t z) const {
	const auto index = indexOf(x, z);
	return index ? std::optional(shades[*index]) : std::nullopt;
}

bool AiGrid::Map::roofedAt(std::int64_t x, std::int64_t z) const {
	const auto index = indexOf(x, z);
	return !index || roofed[*index];
}

std::expected<AiGrid, disc::Error> parseAiGrid(std::span<const std::byte> entry) {
	if (entry.size() < kOffsets) {
		return std::unexpected(corrupt("shorter than its header"));
	}
	const std::size_t count = le32(entry, 0);
	if (count > kMostMaps || !node::fits(entry, kOffsets, 4 * count)) {
		return std::unexpected(corrupt("number of maps"));
	}
	std::vector<std::size_t> offsets;
	for (std::size_t i = 0; i < count; ++i) {
		if (const std::size_t at = le32(entry, kOffsets + 4 * i); at != 0) {
			offsets.push_back(at);
		}
	}
	AiGrid out;
	for (std::size_t i = 0; i < offsets.size(); ++i) {
		const std::size_t at = offsets[i], end = i + 1 < offsets.size() ? offsets[i + 1] : entry.size();
		if (end > entry.size() || at > end || end - at < kHeader) {
			return std::unexpected(corrupt("map outside the entry"));
		}
		AiGrid::Map map;
		for (std::size_t axis = 0; axis < 3; ++axis) {
			map.low[axis] = std::bit_cast<float>(le32(entry, at + 4 * axis));
			map.high[axis] = std::bit_cast<float>(le32(entry, at + 12 + 4 * axis));
			if (!(std::abs(map.low[axis]) < 1e6f) || !(std::abs(map.high[axis]) < 1e6f)) {
				return std::unexpected(corrupt("box of a map"));
			}
		}
		map.width = le32(entry, at + 0x18);
		map.depth = le32(entry, at + 0x1C);
		const std::size_t cells = le32(entry, at + 0x70), table = le32(entry, at + kRows), layers = le32(entry, at + kLayers);
		if (map.depth > entry.size() / kRow || !node::fits(entry, table, kRow * map.depth)) {
			return std::unexpected(corrupt("rows outside the entry"));
		}
		// Just one layer in all of them.
		const std::size_t layer = node::fits(entry, layers, kWord) ? le32(entry, layers) : entry.size();
		if (!node::fits(entry, layer, kLayerCells + 8)) {
			return std::unexpected(corrupt("layer outside the entry"));
		}
		const std::size_t start = le32(entry, layer + kLayerCells), last = le32(entry, layer + kLayerCells + 4);
		if (cells > entry.size() / kWord || start > last || last - start != kWord * cells || !node::fits(entry, start, kWord * cells)) {
			return std::unexpected(corrupt("cells"));
		}
		auto rows = rowsAt(entry, table, map.width, map.depth, cells);
		if (!rows) {
			return std::unexpected(corrupt("rows"));
		}
		map.rows = std::move(*rows);
		map.cells.reserve(cells);
		map.kinds.reserve(cells);
		for (std::size_t k = 0; k < cells; ++k) {
			const std::uint32_t word = le32(entry, start + kWord * k);
			map.cells.push_back((word & 0xFF) == 0xFF ? AiGrid::kBlocked : static_cast<std::uint8_t>(word >> 27));
			map.kinds.push_back(static_cast<std::uint8_t>(word >> 10 & 15));
			map.roofed.push_back((word >> 26 & 1) != 0);
			map.shades.push_back(static_cast<std::uint8_t>(word >> 20 & 3));
		}
		out.maps.push_back(std::move(map));
	}
	return out;
}

}  // namespace socom::formats
