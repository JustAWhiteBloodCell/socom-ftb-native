#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "cache/sha256.h"
#include "vfs/tree.h"

// Files on the player's machine that are taken in place of the disc's. docs/design/overrides.md
namespace socom::overrides {

using disc::Error;
using disc::ErrorCode;

// What a set may hold. They bound the work that a hostile one can ask for.
struct Limits {
	std::size_t files = 20000;  // directories count too
	int depth = 16;
	std::uint64_t fileBytes = std::uint64_t{256} << 20;  // a file is hashed whole, in memory
	std::uint64_t allBytes = std::uint64_t{4} << 30;
};

// Which file it was when the folder was read, to notice that it is another one now.
struct Stamp {
	std::uint64_t device = 0, inode = 0, size = 0;
	std::int64_t seconds = 0, nanoseconds = 0;
	bool operator==(const Stamp &) const = default;
};

struct Item {
	std::string path;  // below its set, as it is spelled there
	Stamp stamp;
	cache::Digest digest{};
};

struct Set {
	std::string name;
	std::vector<Item> items;             // by path; none of a set that is off or refused
	bool off = false;                    // its name begins with _ or .
	std::optional<std::string> refused;  // why
};

struct Folder {
	std::filesystem::path root;
	std::vector<Set> sets;  // by name, byte by byte
};

// Reads the sets of a folder for one disc. One that does not exist has none. A bad set is refused, the others stay.
[[nodiscard]] std::expected<Folder, Error> readFolder(const std::filesystem::path &root, const Limits &limits = {});

// Fills out from a file of a set, or fails, also if it is not the file any more that it was when the folder was read.
[[nodiscard]] std::expected<void, Error> readItem(const std::filesystem::path &root, const std::string &set, const Item &item, std::uint64_t offset, std::span<std::byte> out);

// Where the folders of all discs are by default. Nothing if neither XDG_DATA_HOME nor HOME is an absolute path.
[[nodiscard]] std::optional<std::filesystem::path> userDirectory();

}  // namespace socom::overrides
