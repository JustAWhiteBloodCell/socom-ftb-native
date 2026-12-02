#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <vector>

#include "disc/disc.h"

namespace socom::formats {

// Where in a level people can go: cells of squares on maps that may be over one another. docs/re/gameplay-ai.md
struct AiGrid {
	static constexpr float kCell = 10;
	struct Row {
		std::uint32_t first = 0, last = 0;  // cells along x that there are, without last
		std::size_t index = 0;              // of the first one
	};
	struct Map {
		std::array<float, 3> low{}, high{};
		std::uint32_t width = 0, depth = 0;
		std::vector<Row> rows;             // one for each depth
		std::vector<std::uint8_t> cells;  // the clearance, 0 to 31, or kBlocked
		std::vector<std::uint8_t> kinds;  // 0 to 15
		std::vector<bool> roofed;         // what is called from the air does not come there
		std::vector<std::uint8_t> shades;  // how dark it is, 0 to 3, docs/re/ui-hud.md
		// Of a cell; blocked, and of the kind where nobody goes, where there is none.
		[[nodiscard]] std::uint8_t at(std::int64_t x, std::int64_t z) const;
		[[nodiscard]] std::uint8_t kindAt(std::int64_t x, std::int64_t z) const;
		// So is where there is no cell.
		[[nodiscard]] bool roofedAt(std::int64_t x, std::int64_t z) const;
		// None where there is no cell.
		[[nodiscard]] std::optional<std::uint8_t> shadeAt(std::int64_t x, std::int64_t z) const;

	private:
		[[nodiscard]] std::optional<std::size_t> indexOf(std::int64_t x, std::int64_t z) const;
	};
	static constexpr std::uint8_t kBlocked = 0xFF, kNoKind = 10;
	std::vector<Map> maps;
};

// Parses an AIMi entry.
[[nodiscard]] std::expected<AiGrid, disc::Error> parseAiGrid(std::span<const std::byte> entry);

}  // namespace socom::formats
