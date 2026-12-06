#pragma once

#include <expected>
#include <span>
#include <string_view>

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

}  // namespace socom::formats
