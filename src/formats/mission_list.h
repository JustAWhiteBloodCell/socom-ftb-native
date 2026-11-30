#pragma once

#include <cstdint>
#include <expected>
#include <span>
#include <vector>

#include "disc/disc.h"

namespace socom::formats {

using disc::Error;
using disc::ErrorCode;

// What the campaign's map tells of a mission, docs/re/ui-missions.md. Texts are hashes of the disc's table.
struct MissionCard {
	std::uint32_t mission = 0;  // the hash of its name
	std::uint32_t level = 0;    // a hash
	std::uint32_t title = 0, briefing = 0, terrain = 0, overview = 0;
};

// The missions of a MINl entry that the story has. Others, which are made up as they come, are left out.
[[nodiscard]] std::expected<std::vector<MissionCard>, Error> parseMissionList(std::span<const std::byte> entry);

// The hash of the mission that an MSNd entry is, or of the level for one that is made up as it comes.
[[nodiscard]] std::expected<std::uint32_t, Error> missionOf(std::span<const std::byte> entry);

}  // namespace socom::formats
