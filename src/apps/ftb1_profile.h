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

// Fireteam Bravo 1's profile as the engine keeps it, in a file of its own format in the player's data directory (docs/re/ftb1.md, the
// screen keyboard). The game keeps its profile on the memory stick; this file is not that save, and nothing reads or writes one.
namespace socom::apps {

struct Ftb1Profile {
	// What the program's keyboards put into variables, by the variables' hashes: the profile's name in PROFILENAMEVAR.
	std::map<std::uint32_t, std::string> lines;
	static constexpr std::size_t kMostLines = 64;
	static constexpr std::size_t kLongestLine = 255;
	bool operator==(const Ftb1Profile &) const = default;
};

// Bytes with a version, the disc's ID and a checksum.
[[nodiscard]] std::vector<std::byte> saveFtb1Profile(const Ftb1Profile &profile, const std::string &disc);
// The profile, if the bytes are whole, of this version and of this disc. Otherwise why not.
[[nodiscard]] std::expected<Ftb1Profile, std::string> loadFtb1Profile(std::span<const std::byte> bytes, const std::string &disc);

// The file's, or none if there is no such file.
[[nodiscard]] std::expected<std::optional<Ftb1Profile>, std::string> readFtb1Profile(const std::filesystem::path &file, const std::string &disc);
// Replaces the file at once, so that it is the old one or the new one. Makes its directory.
[[nodiscard]] std::expected<void, std::string> writeFtb1Profile(const std::filesystem::path &file, const Ftb1Profile &profile, const std::string &disc);

}  // namespace socom::apps
