#pragma once

#include <array>
#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "disc/disc.h"
#include "formats/mission.h"

namespace socom::formats {

using disc::Error;
using disc::ErrorCode;

// The tactical map of an AIMm entry, docs/re/ui-hud.md.
struct MapLine {
	std::uint8_t type = 0;  // of the entry that says the colors
	bool filled = false;
	std::uint32_t number = 0;  // of an area, by which objectives name it
	std::vector<std::array<float, 2>> points;  // x and z in the level
};

struct LineMap {
	std::array<float, 2> low{}, high{};  // of its box, x and z
	std::vector<MapLine> lines;
};

// The lines sit 40 after a map's routes in both games (ui-hud-ftb1.md, "Tactical map").
[[nodiscard]] std::expected<std::vector<LineMap>, Error> readLineMaps(std::span<const std::byte> entry, RegionsLayout layout);
// The same for Fireteam Bravo 2's layout.
[[nodiscard]] std::expected<std::vector<LineMap>, Error> parseLineMaps(std::span<const std::byte> entry);

// What an MSNd entry tells of an objective. Texts are hashes of the disc's table, 0 for none.
struct ObjectiveText {
	std::uint32_t title = 0, description = 0;
	bool secondary = false;
	std::size_t parts = 1;  // how many have to be done
	std::vector<std::uint32_t> areas;  // numbers of lines of the map
	std::array<float, 2> at{};  // x and z, likely of its area
};

[[nodiscard]] std::expected<std::vector<ObjectiveText>, Error> parseObjectiveTexts(std::span<const std::byte> entry);

// What Fireteam Bravo 1's objective_list.rdr tells the map page of an objective (missions-ftb1.md), in the list's order.
struct ObjectiveName {
	std::string name;
	std::uint32_t shownBy = 0;  // DISPLAY_VALVE: the variable that shows it, as hashed by name; 0: always shown
	bool sub = false;           // listed under the one before
	std::vector<std::uint32_t> areas;  // LINE_IDS: numbers of lines of the map
	std::optional<std::array<float, 2>> at;  // LOCATION: x and z
	bool operator==(const ObjectiveName &) const = default;
};
[[nodiscard]] std::expected<std::vector<ObjectiveName>, Error> readObjectiveNames(std::span<const std::byte> entry);

}  // namespace socom::formats
