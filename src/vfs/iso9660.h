#pragma once

#include <map>
#include <string_view>

#include "disc/disc.h"

namespace socom::vfs {

using disc::Error;
using disc::ErrorCode;

struct Entry {
	std::string path;  // as on the disc, '/' between parts, no leading '/', no version suffix
	bool directory = false;
	std::uint64_t offset = 0;  // on the disc
	std::uint64_t size = 0;    // 0 for a directory
};

// The file tree of an ISO9660 disc. The whole tree is read and checked at open, so a damaged
// directory is found there and not in the middle of a game.
class IsoTree {
public:
	[[nodiscard]] static std::expected<IsoTree, Error> open(std::unique_ptr<disc::Disc> disc);

	// Keyed by lower-case path, so iteration order is stable. The root is not in it.
	[[nodiscard]] const std::map<std::string, Entry, std::less<>> &entries() const { return entries_; }

	// Ignores ASCII case and leading slashes. Null if there is no such file or directory.
	[[nodiscard]] const Entry *find(std::string_view path) const;

	// Fills out completely from a file, starting at offset within it, or fails.
	[[nodiscard]] std::expected<void, Error> read(const Entry &file, std::uint64_t offset, std::span<std::byte> out);

private:
	std::unique_ptr<disc::Disc> disc_;
	std::map<std::string, Entry, std::less<>> entries_;
};

}  // namespace socom::vfs
