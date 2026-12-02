#pragma once

#include <array>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>

#include "overrides/folder.h"

// Single entries of a ZDB in place of the disc's. docs/design/overrides.md, section 2.
namespace socom::overrides {

// An entry of a ZDB, by the name of a file: NAME.TYPE, with %XX for a byte that a file name should not have.
struct EntryName {
	std::string name;
	std::array<char, 4> type{};
	bool operator==(const EntryName &) const = default;
};
[[nodiscard]] std::expected<EntryName, std::string> entryName(std::string_view file);
// Without case, as entries are compared.
[[nodiscard]] std::string keyOf(const EntryName &entry);

// What a set has for an entry: its data, or that it is removed.
struct EntryOverride {
	EntryName entry;
	std::string set;
	std::optional<Item> item;  // none: removed
	std::uint32_t crc = 0;     // of the data
	std::string path;          // of the archive and the entry, as the set spells it
	std::shared_ptr<const std::vector<std::byte>> made;  // made of a table and its keys, in place of an item
	bool operator==(const EntryOverride &) const = default;
};
using EntryOverrides = std::map<std::string, EntryOverride>;  // by keyOf

// Fills out from bytes at an offset, or fails.
using Reader = std::function<std::expected<void, Error>(std::uint64_t offset, std::span<std::byte> out)>;
// The same of a file of a set.
using ItemReader = std::function<std::expected<void, Error>(const std::string &set, const Item &item, std::uint64_t offset, std::span<std::byte> out)>;

// A ZDB made anew from another and what sets have for its entries. Replaced entries keep their place and the old one's spelling,
// new ones follow at the end by name, and removed ones are gone.
class Composed {
public:
	// base: the archive without these, of size bytes. Fails with why, if it is no ZDB or does not fit.
	[[nodiscard]] static std::expected<Composed, std::string> compose(const Reader &base, std::uint64_t size, const EntryOverrides &overrides);

	[[nodiscard]] std::uint64_t size() const { return size_; }
	// Whether the base has an entry of this key.
	[[nodiscard]] bool had(const std::string &key) const { return had_.contains(key); }
	[[nodiscard]] std::expected<void, Error> read(const Reader &base, const ItemReader &items, std::uint64_t offset, std::span<std::byte> out) const;

private:
	// Where the data of an entry is in the archive that is made, and where it comes from.
	struct Piece {
		std::uint64_t at = 0;
		std::uint32_t size = 0;
		std::uint64_t from = 0;                // in the base, if it is the base's
		std::optional<EntryOverride> override;  // else
	};

	std::vector<std::byte> head_;  // header and table, and zeros up to the data
	std::vector<Piece> pieces_;    // in order
	std::uint64_t size_ = 0;
	std::set<std::string> had_;
};

}  // namespace socom::overrides
