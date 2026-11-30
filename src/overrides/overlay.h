#pragma once

#include <memory>

#include "overrides/folder.h"

namespace socom::overrides {

// What became of a file of a set, or of a set.
struct Row {
	enum class What { Replaced, Added, Shadowed, Unused, Refused, Off };
	What what;
	std::string set;
	std::string path;  // as on the disc where it has it. Empty for a set
	std::string why;   // of a set that is refused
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
	using Files = std::map<std::string, Taken>;  // by key

	Overlay() = default;
	[[nodiscard]] std::expected<void, std::string> apply(const Set &set);

	std::unique_ptr<vfs::Tree> disc_;
	std::filesystem::path root_;
	vfs::Entries entries_;
	Files files_;
	std::vector<Row> rows_;
};

}  // namespace socom::overrides
