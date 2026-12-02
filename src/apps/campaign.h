#pragma once

#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <map>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <vector>

namespace socom::apps {

// What socom_play ends with when the mission is won, for socom_menu.
inline constexpr int kWon = 10;
// And when it is lost.
inline constexpr int kLost = 11;
// And when the window that it was given was closed.
inline constexpr int kClosed = 12;

// What of the menus stays when they end.
struct Campaign {
	std::map<std::uint32_t, std::uint32_t> regions;    // how far the missions are, by hashes of their names
	std::map<std::uint32_t, std::uint32_t> variables;  // of scripts, by hashes of their names
	std::map<std::string, double> options;             // by the names movies have for them
	std::uint32_t equity = 0;                          // command equity
	std::uint32_t place = 0;                           // on the map
	static constexpr std::size_t kLongestName = 63;
	std::string name;                                  // of the profile
	std::set<std::uint32_t> bought;                    // with command equity: names of weapons and attachments
	static constexpr std::size_t kMostBought = 1024;
	static constexpr std::uint8_t kMostStrikes = 3;
	std::uint8_t strikes = 1;                          // air strikes for a mission
	std::int32_t influence = 0;                        // local influence
	static constexpr std::int32_t kMostInfluence = 0xFFFFFF;  // either way
	static constexpr std::uint8_t kMostDrops = 1;
	std::uint8_t drops = 1;                            // supply drops for a mission
	bool operator==(const Campaign &) const = default;
};

// Bytes with a version, the disc's ID and a checksum.
[[nodiscard]] std::vector<std::byte> saveCampaign(const Campaign &campaign, const std::string &disc);
// The campaign, if the bytes are whole and of this version and disc. Otherwise why not.
[[nodiscard]] std::expected<Campaign, std::string> loadCampaign(std::span<const std::byte> bytes, const std::string &disc);

// The file's, or none if there is no such file.
[[nodiscard]] std::expected<std::optional<Campaign>, std::string> readCampaign(const std::filesystem::path &file, const std::string &disc);
// The same, or what an older file has if there is no such file. The older one stays as it is.
[[nodiscard]] std::expected<std::optional<Campaign>, std::string> readCampaign(const std::filesystem::path &file, const std::filesystem::path &older, const std::string &disc);
// Copies a file that is there to a name of its own beside it, before something else takes its place. Without one, or if it is of this version and not asked for, it does nothing.
[[nodiscard]] std::expected<void, std::string> setAside(const std::filesystem::path &file, bool whatever);
// Replaces the file at once: it is the old one or the new one. Makes its directory.
[[nodiscard]] std::expected<void, std::string> writeCampaign(const std::filesystem::path &file, const Campaign &campaign, const std::string &disc);

// What the player saves, beside what is kept by itself in a file: written, read, and deleted, after which a copy of it is still there. Reading says if there is none.
[[nodiscard]] std::expected<void, std::string> writeSaved(const std::filesystem::path &file, const Campaign &campaign, const std::string &disc);
[[nodiscard]] std::expected<Campaign, std::string> readSaved(const std::filesystem::path &file, const std::string &disc);
// The same as reading, but first what is played now is kept in the file and set aside, so that it is not lost. If that cannot be done nothing is read.
[[nodiscard]] std::expected<Campaign, std::string> backToSaved(const std::filesystem::path &file, const Campaign &now, const std::string &disc);
[[nodiscard]] std::expected<void, std::string> deleteSaved(const std::filesystem::path &file);

// What a mission hands back to the menus when it ends, besides how.
struct MissionResult {
	std::uint32_t equity = 0;  // that was earned
	std::uint8_t strikes = 0;  // that were not called
	std::int32_t influence = 0;  // local influence that was earned, or lost
	std::uint8_t drops = 0;      // supply drops that were not called
	bool operator==(const MissionResult &) const = default;
};
[[nodiscard]] std::expected<void, std::string> writeResult(const std::filesystem::path &file, const MissionResult &result);
// None if there is no such file, or it is anything else.
[[nodiscard]] std::optional<MissionResult> readResult(const std::filesystem::path &file);

}  // namespace socom::apps
