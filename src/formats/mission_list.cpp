#include "formats/mission_list.h"

#include <string>

#include "formats/node.h"

namespace socom::formats {

namespace {

constexpr std::size_t kList = 0x10, kRecord = 0x38, kIntelAt = 0x24, kIntelCount = 0x2C, kBlock = 0x30;  // in a record
constexpr std::size_t kSections = 0x1C, kHeader = 0x90, kCard = 0x8C, kObjective = 0xA0;
constexpr std::size_t kLevel = 0x08, kTitle = 0x0C, kBriefing = 0x10, kTerrain = 0x14, kOverview = 0x20, kOrders = 0x24, kPicture = 0x28;  // in a card
constexpr std::size_t kIntel = 0x10, kMostIntel = 64;
constexpr std::size_t kMost = 4096;

Error corrupt(const std::string &what) { return Error{ErrorCode::Corrupt, "list of missions: " + what}; }

}  // namespace

std::expected<std::vector<MissionCard>, Error> parseMissionList(std::span<const std::byte> entry) {
	if (entry.size() < kList + 16) {
		return std::unexpected(corrupt("shorter than its header"));
	}
	const std::size_t begin = le32(entry, kList), end = le32(entry, kList + 4);
	if (begin > end || end > entry.size() || (end - begin) % kRecord != 0 || (end - begin) / kRecord > kMost) {
		return std::unexpected(corrupt("records"));
	}
	std::vector<MissionCard> out;
	for (std::size_t at = begin; at < end; at += kRecord) {
		const std::size_t block = le32(entry, at + kBlock);
		if (block == 0) {
			continue;  // of a place, with a text only
		}
		if (!node::fits(entry, block, kHeader)) {
			return std::unexpected(corrupt("mission outside the entry"));
		}
		const std::size_t card = le32(entry, block + kSections), cardEnd = le32(entry, block + kSections + 4);
		if (card > cardEnd || !node::fits(entry, card, cardEnd - card)) {
			return std::unexpected(corrupt("mission"));
		}
		if (cardEnd - card != kCard) {
			continue;  // one that is made up as it comes
		}
		MissionCard one;
		one.mission = le32(entry, at);
		if (le32(entry, card + 4) != one.mission) {
			return std::unexpected(corrupt("a mission of another name"));
		}
		one.level = le32(entry, card + kLevel);
		one.title = le32(entry, card + kTitle);
		one.briefing = le32(entry, card + kBriefing);
		one.terrain = le32(entry, card + kTerrain);
		one.overview = le32(entry, card + kOverview);
		one.orders = le32(entry, card + kOrders);
		one.picture = le32(entry, card + kPicture);
		const std::size_t intel = le32(entry, at + kIntelAt), count = le32(entry, at + kIntelCount);
		if (count > kMostIntel || !node::fits(entry, intel, count * kIntel)) {
			return std::unexpected(corrupt("intel"));
		}
		for (std::size_t i = intel; i < intel + count * kIntel; i += kIntel) {
			const Intel known{static_cast<std::int32_t>(le32(entry, i)), le32(entry, i + 4), le32(entry, i + 8), le32(entry, i + 12)};
			if (!one.intel.empty() && one.intel.back().influence >= known.influence) {
				return std::unexpected(corrupt("intel out of order"));
			}
			one.intel.push_back(known);
		}
		out.push_back(std::move(one));
	}
	return out;
}

std::expected<std::uint32_t, Error> missionOf(std::span<const std::byte> entry) {
	if (entry.size() < kHeader) {
		return std::unexpected(corrupt("a mission shorter than its header"));
	}
	const std::size_t card = le32(entry, kSections);
	if (!node::fits(entry, card, 8)) {
		return std::unexpected(corrupt("mission"));
	}
	return le32(entry, card + 4);
}

}  // namespace socom::formats
