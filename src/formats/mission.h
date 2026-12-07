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
		bool patrols = false;                    // what its people do, if it is that
		std::array<std::uint32_t, 3> routes{};  // along one of these, by their names, or 0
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
		std::size_t task = 0;
		std::size_t group = 0;
		std::size_t kind = 0;
	};
	struct Task {
		std::uint32_t kind = 0;  // 1 is to kill somebody, 2 and 3 take and restrain them, 5 picks something up, 6 photographs, 8 demolishes, 11 is to kill, 12 to be somewhere
		std::uint32_t variable = 0;  // by its name: 1 when it is done
		std::uint32_t script = 0;    // of kind 0: the one that does it, or 0
		std::uint32_t then = 0;      // a script that is called when it is done, or 0
		std::uint32_t node = 0;      // of kinds 5 to 8: of the level, what it is about
		std::uint32_t title = 0;     // of those: the same for all of which one is to be found, or 0
		std::size_t group = 0;       // of kinds 2 and 3
		std::vector<std::uint32_t> regions;  // of kind 12, their numbers
		std::vector<std::size_t> areas;      // of kind 11
		std::uint32_t points = 0;            // of command equity, when it is done, with what its person is worth
		std::int32_t influence = 0;          // and of local influence
	};
	struct Objective {
		std::uint32_t variable = 0;  // by its name: 1 when it is done, 2 when it has failed
		std::uint32_t active = 0;    // the variable that is 1 when it counts
		std::uint32_t then = 0;    // a script that is called when it is done, or 0
		std::uint32_t possible = 0;      // the variable that is 1 when its objects can be used
		bool possibleFromStart = false;
		bool primary = false;
		bool last = false;       // a way out: the mission goes on until it is done
		bool fromStart = false;  // active when the mission starts
		std::vector<std::size_t> after;  // of the objectives: when they are done it becomes active and can be done
		std::vector<std::vector<std::size_t>> sets;  // of tasks
		std::uint32_t points = 0;  // of command equity, when it is done
		std::int32_t influence = 0;  // and of local influence
		Amount amount{};  // of its tasks that are there, not counting those to kill in areas and places; 0: all
		bool bonus = false;  // neither primary nor secondary. docs/re/gameplay-stats.md
	};
	// Somebody with a name of their own. The first four are the two teams.
	struct Named {
		std::uint32_t name = 0;  // a hash
		std::uint32_t type = 0;  // of character
		std::string place;       // of the regions, or none
		std::array<float, 3> position{};  // without a place
		std::uint32_t way = 0;   // that they look: an eighth of a turn each, from -z to the right
		std::uint32_t side = 0;  // as a person's
		std::uint32_t script = 0;  // their own, which begins with the mission, or 0: Fireteam Bravo 1's NAME_start (missions-ftb1.md)
		std::uint32_t alive = 0;   // the variable that is 1 while they live, or 0: Fireteam Bravo 1's NAME_valve_alive (missions-ftb1.md)
	};
	static constexpr std::size_t kTeams = 4, kPlayer = 0, kMate = 2, kChoices = 3;
	// Which of the named are the player and the teammate; the first `count` are the teams, the rest others. `choices` is how
	// many characters after the player the team screen offers as the teammate, 0 if the game gives the mate and no choice.
	// FTB2's are the constants above; another game's reader of named people says its own (docs/re/missions-ftb1.md).
	struct Team {
		std::size_t player = kPlayer, mate = kMate, count = kTeams, choices = kChoices;
		bool operator==(const Team &) const = default;
	};
	Team team{};
	std::vector<Named> named;
	std::vector<Task> tasks;
	std::vector<Objective> objectives;
	bool madeUp = false;  // a dynamic mission, of its template (sim::makeUp)
	std::vector<std::vector<std::uint32_t>> kinds;  // names of types of characters
	std::vector<std::vector<Part>> lineups;
	std::vector<Group> groups;
	std::vector<Area> areas;
	std::vector<std::vector<Single>> singles;  // in sets, each of one objective
};

// Parses what is known of an MSNd entry.
[[nodiscard]] std::expected<Mission, Error> parseMission(std::span<const std::byte> entry);

// Parses what is known of an MSNv entry.
[[nodiscard]] std::expected<std::vector<Mission::Named>, Error> parseNamed(std::span<const std::byte> entry);

// The level's part of how well anyone in it is hidden, from a MISN entry: the first number of the record that its word 44 points at. docs/re/ui-hud.md
[[nodiscard]] std::expected<float, Error> parseConcealment(std::span<const std::byte> entry);

// Named places on the maps of a mission.
struct Regions {
	struct Map {
		std::array<float, 3> low{}, high{};
	};
	struct Region {
		std::string name;
		std::uint32_t number = 0;
		std::size_t map = 0;
		std::array<std::uint32_t, 2> first{}, across{};  // cells, along x and z
	};
	struct Place {
		std::string name;
		std::size_t map = 0;
		std::array<float, 3> position{};
		bool marked = false;  // in the picture, until a script hides it
	};
	// What those who patrol go along.
	struct Route {
		std::uint32_t name = 0;  // a hash
		std::size_t map = 0;
		std::vector<std::array<float, 2>> points;  // along x and z
		bool operator==(const Route &) const = default;
	};
	// Where there is sky, by the cells of a map of ways: what is called from the air comes there. Not of the entry.
	struct Sky {
		std::array<float, 2> low{};  // along x and z
		std::uint32_t width = 0, depth = 0;
		std::vector<bool> open;      // row after row
	};
	std::vector<Sky> skies = {};
	static constexpr float kCell = 10;
	std::vector<Map> maps;
	std::vector<Region> regions;
	std::vector<Route> routes;
	std::vector<Place> places;
};

// How a game lays out its AIMm entries: where in a map its routes are, Fireteam Bravo 2's at 84 and Fireteam Bravo 1's at
// 74 (docs/re/missions-ftb1.md, "Routes").
struct RegionsLayout {
	std::size_t routes = 0x84;
	std::size_t regions = 0x50;  // the vector of a map's regions, from where its list begins
};

// Reads what is known of an AIMm entry of that layout.
[[nodiscard]] std::expected<Regions, Error> readRegions(std::span<const std::byte> entry, RegionsLayout layout);
// The same for Fireteam Bravo 2's layout.
[[nodiscard]] std::expected<Regions, Error> parseRegions(std::span<const std::byte> entry);

}  // namespace socom::formats
