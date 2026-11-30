#pragma once

#include <map>
#include <span>
#include <string>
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

using Entries = std::map<std::string, Entry, std::less<>>;

// A path as entries are keyed: in lower case (ASCII), without leading slashes.
[[nodiscard]] std::string keyOf(std::string_view path);

// The files of a disc, or what stands for them.
class Tree {
public:
	virtual ~Tree() = default;

	// Keyed by keyOf, so iteration order is stable. The root is not in it.
	[[nodiscard]] virtual const Entries &entries() const = 0;

	// Fills out completely from a file, starting at offset within it, or fails.
	[[nodiscard]] virtual std::expected<void, Error> read(const Entry &file, std::uint64_t offset, std::span<std::byte> out) = 0;

	// Ignores ASCII case and leading slashes. Null if there is no such file or directory.
	[[nodiscard]] const Entry *find(std::string_view path) const;

protected:
	// Trees are moved as what they are, never as this.
	Tree() = default;
	Tree(const Tree &) = default;
	Tree(Tree &&) = default;
	Tree &operator=(const Tree &) = default;
	Tree &operator=(Tree &&) = default;
};

// The disc's ID, such as UCUS-00000, as UMD_DATA.BIN has it.
[[nodiscard]] std::expected<std::string, Error> discId(Tree &tree);

}  // namespace socom::vfs
