#pragma once

#include "formats/level.h"

namespace socom::formats {

// A world of nodes alone, with no regions, cells or placements, as Fireteam Bravo 1's levels are, docs/re/levels.md.
class LevelNodes final : public LevelReader {
public:
	[[nodiscard]] std::expected<std::optional<Level>, Error> read(std::span<const std::byte> entry, const std::vector<Part> &parts, const std::set<std::uint32_t> &hide,
																  const std::set<std::uint32_t> &apart) const override {
		return parseLevelNodes(entry, parts, hide, apart);
	}
	[[nodiscard]] std::string_view layout() const override { return "level-nodes"; }
};

}  // namespace socom::formats
