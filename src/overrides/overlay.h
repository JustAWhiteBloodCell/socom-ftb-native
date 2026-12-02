#pragma once

#include <memory>

#include "overrides/archive.h"

namespace socom::overrides {

// What became of a file of a set, or of a set.
struct Row {
	enum class What { Replaced, Added, Removed, Shadowed, Unused, Refused, Off };
	What what;
	std::string set;
	std::string path;  // as on the disc where it has it, and an entry of an archive below it. Empty for a set
	std::string why;   // of a set that is refused, or that a file is not read before it is used
};

// The files of a disc with the overrides of a folder in place of some.
class Overlay final : public vfs::Tree {
public:
	// A set that does not fit the disc is refused as a whole.
	[[nodiscard]] static Overlay over(std::unique_ptr<vfs::Tree> disc, Folder folder);

	[[nodiscard]] const vfs::Entries &entries() const override { return entries_; }
	[[nodiscard]] std::expected<void, Error> read(const vfs::Entry &file, std::uint64_t offset, std::span<std::byte> out) override;

	// By set, then by path.
	[[nodiscard]] const std::vector<Row> &rows() const { return rows_; }

	// Of what is in effect, whatever its sets are called. Zeros if there is nothing.
	[[nodiscard]] cache::Digest fingerprint() const;

private:
	struct Taken {
		std::string set;
		Item item;
	};
	using Files = std::map<std::string, Taken>;              // by key
	using Parts = std::map<std::string, EntryOverrides>;     // by the key of the archive
	using Archives = std::map<std::string, Composed>;        // the same
	using ZarParts = std::map<std::string, ZarOverrides>;    // the same, of ZARs
	using ZarArchives = std::map<std::string, ComposedZar>;  // the same
	// A table that sets add keys to: its entry, where it is, and by key the file of the set that has it, with its row's path.
	struct Table {
		EntryName entry;
		std::string path;
		std::map<std::uint32_t, std::pair<Taken, std::string>> keys;
	};
	using Tables = std::map<std::string, std::map<std::string, Table>>;  // by the archive's key, then the entry's

	Overlay() = default;
	[[nodiscard]] std::expected<void, std::string> apply(const Set &set);
	// The tables of an archive with their keys put in, among its entries.
	[[nodiscard]] std::expected<void, std::string> putTables(const Reader &base, std::uint64_t size, EntryOverrides &merged, const std::map<std::string, Table> &tables) const;
	// What an archive is without the entries of sets: the disc's file, or a set's in its place.
	[[nodiscard]] Reader baseOf(const Files &files, const std::string &key) const;

	std::unique_ptr<vfs::Tree> disc_;
	std::filesystem::path root_;
	vfs::Entries entries_;
	Files files_;
	Parts parts_;
	Archives archives_;
	ZarParts zarParts_;
	ZarArchives zarArchives_;
	Tables tables_;
	std::vector<Row> rows_;
};

}  // namespace socom::overrides
