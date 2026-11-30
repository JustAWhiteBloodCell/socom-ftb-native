#pragma once

#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace socom::apps {

// What socom_play ends with when the mission is won, for socom_menu.
inline constexpr int kWon = 10;
// And when it is lost.
inline constexpr int kLost = 11;

// What of the menus stays when they end.
struct Campaign {
	std::map<std::uint32_t, std::uint32_t> regions;    // how far the missions are, by hashes of their names
	std::map<std::uint32_t, std::uint32_t> variables;  // of scripts, by hashes of their names
	std::map<std::string, double> options;             // by the names movies have for them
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
// Replaces the file at once: it is the old one or the new one. Makes its directory.
[[nodiscard]] std::expected<void, std::string> writeCampaign(const std::filesystem::path &file, const Campaign &campaign, const std::string &disc);

// Where what players made is kept, unlike the cache. Nothing if neither XDG_DATA_HOME nor HOME is an absolute path.
[[nodiscard]] std::optional<std::filesystem::path> userDataDirectory();

}  // namespace socom::apps
