#pragma once

#include <array>
#include <cstdint>
#include <expected>
#include <span>
#include <string>
#include <vector>

#include "disc/disc.h"

namespace socom::formats {

using disc::Error;
using disc::ErrorCode;

// Who can be in a mission. docs/re/people.md
struct Mission {
	// Some number of people.
	struct Amount {
		std::uint32_t least = 0;
		std::uint32_t more = 0;  // up to that many more
	};
	// Who a group is made of.
	struct Slot {
		enum class What : std::uint8_t { Nobody, Kind, Lineup };
		What what = What::Nobody;
		std::size_t number = 0;  // a place in kinds or lineups
		Amount amount;           // of people, or of times the line-up
	};
	struct Group {
		std::string name;
		std::vector<std::array<std::uint16_t, 2>> cells;  // where they can stand, in the region of the group's name
		std::array<Slot, 3> slots;
		float height = 0;
	};
	// Groups of which some are there.
	struct Area {
		std::array<std::uint32_t, 3> counts{};  // how many, for each slot
		std::vector<std::size_t> groups;
	};
	struct Part {
		std::size_t kind = 0;
		Amount amount;
	};
	// One person that a task is about.
	struct Single {
		std::size_t group = 0;
		std::size_t kind = 0;
	};
	std::vector<std::vector<std::uint32_t>> kinds;  // names of types of characters
	std::vector<std::vector<Part>> lineups;
	std::vector<Group> groups;
	std::vector<Area> areas;
	std::vector<std::vector<Single>> singles;  // in sets, each of one objective
};

// Parses what is known of an MSNd entry.
[[nodiscard]] std::expected<Mission, Error> parseMission(std::span<const std::byte> entry);

// Named places on the maps of a mission.
struct Regions {
	struct Map {
		std::array<float, 3> low{}, high{};
	};
	struct Region {
		std::string name;
		std::size_t map = 0;
		std::array<std::uint32_t, 2> first{}, across{};  // cells, along x and z
	};
	static constexpr float kCell = 10;
	std::vector<Map> maps;
	std::vector<Region> regions;
};

// Parses what is known of an AIMm entry.
[[nodiscard]] std::expected<Regions, Error> parseRegions(std::span<const std::byte> entry);

}  // namespace socom::formats
