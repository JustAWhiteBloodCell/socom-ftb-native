#pragma once

#include "formats/level.h"

namespace socom::formats {

// A world with its regions, their cells and placements, as Fireteam Bravo 2's levels have, docs/re/levels.md.
class LevelRegions final : public LevelReader {
public:
	[[nodiscard]] std::expected<std::optional<Level>, Error> read(std::span<const std::byte> entry, const std::vector<Part> &parts, const std::set<std::uint32_t> &hide,
																  const std::set<std::uint32_t> &apart) const override {
		return parseLevel(entry, parts, hide, apart);
	}
	[[nodiscard]] std::string_view layout() const override { return "level-regions"; }
};

}  // namespace socom::formats
