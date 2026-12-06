#pragma once

#include <expected>
#include <span>
#include <string_view>
#include <vector>

#include "formats/mission.h"

// How a game says what is to be done in a mission (docs/design/games.md). FTB2 keeps it in an MSNd entry, FTB1 in a ZRDR
// tree of objectives (docs/re/missions-ftb1.md). The profile hands over the reader of its game.
namespace socom::formats {

// Which entry of a mission's file a reader takes.
struct MissionEntry {
	std::string_view type;
	std::string_view name;  // empty: the first of its type
};

class MissionReader {
public:
	virtual ~MissionReader() = default;
	[[nodiscard]] virtual MissionEntry entry() const = 0;
	// What is known of the mission in that entry. Bytes that are not of this layout are an error that names it.
	[[nodiscard]] virtual std::expected<Mission, Error> read(std::span<const std::byte> entry) const = 0;
	// Such as "mission-msnd", for messages.
	[[nodiscard]] virtual std::string_view layout() const = 0;
};

// FTB2's: an MSNd entry, as parseMission reads it.
class MissionMsnd final : public MissionReader {
public:
	[[nodiscard]] MissionEntry entry() const override { return {"MSNd", ""}; }
	[[nodiscard]] std::expected<Mission, Error> read(std::span<const std::byte> entry) const override;
	[[nodiscard]] std::string_view layout() const override { return "mission-msnd"; }
};

// FTB1's: the objectives alone, from `objective_list.rdr`. It has no tasks, so its scripts set the objectives' variables.
class MissionObjectives final : public MissionReader {
public:
	[[nodiscard]] MissionEntry entry() const override { return {"ZRDR", "objective_list.rdr"}; }
	[[nodiscard]] std::expected<Mission, Error> read(std::span<const std::byte> entry) const override;
	[[nodiscard]] std::string_view layout() const override { return "mission-objectives"; }
};

// Who a mission names (its MSNv entry), and which of them are the player and the teammate.
class NamedReader {
public:
	struct Team {
		std::size_t player = 0, mate = 0;
		std::size_t count = 0;  // the first so many are the teams; the rest are others
	};
	virtual ~NamedReader() = default;
	[[nodiscard]] virtual std::expected<std::vector<Mission::Named>, Error> read(std::span<const std::byte> entry) const = 0;
	[[nodiscard]] virtual Team team() const = 0;
	[[nodiscard]] virtual std::string_view layout() const = 0;
};

// FTB2's: records of 1BC bytes, as parseNamed reads them; four of the two teams, the teammate the third.
class NamedMsnv1bc final : public NamedReader {
public:
	[[nodiscard]] std::expected<std::vector<Mission::Named>, Error> read(std::span<const std::byte> entry) const override;
	[[nodiscard]] Team team() const override { return {Mission::kPlayer, Mission::kMate, Mission::kTeams}; }
	[[nodiscard]] std::string_view layout() const override { return "named-1bc"; }
};

// FTB1's: records of 1A0 bytes with the callsign written out; the player and the teammate are the first two. docs/re/missions-ftb1.md
class NamedMsnv1a0 final : public NamedReader {
public:
	[[nodiscard]] std::expected<std::vector<Mission::Named>, Error> read(std::span<const std::byte> entry) const override;
	[[nodiscard]] Team team() const override { return {0, 1, 2}; }
	[[nodiscard]] std::string_view layout() const override { return "named-1a0"; }
};

}  // namespace socom::formats
